#include "ARToolKit5Tracker"
#include "ARToolKit5Targets"

#include "osgART/PluginManager"
#include "osgART/Utils"
#include "osgART/Video"
#include "osgART/CameraConfiguration"

#include <osg/Image>
#include <osg/Notify>
#include <osg/GL>
#include <osgDB/FileUtils>

#include <cstring>

#ifndef GL_ABGR_EXT
#  define GL_ABGR_EXT 0x8000
#endif

osgART::PluginProxy<osgART::ARToolKit5Tracker> g_artoolkit5tracker("osgart_tracker_artoolkit5");

const int   osgART::ARToolKit5Tracker::ARTOOLKIT5_DEFAULT_THRESHOLD = 100;
const float osgART::ARToolKit5Tracker::ARTOOLKIT5_DEFAULT_NEAR_PLANE = 10.0f;
const float osgART::ARToolKit5Tracker::ARTOOLKIT5_DEFAULT_FAR_PLANE = 5000.0f;

namespace osgART {

// ---------------------------------------------------------------------------
// camera calibration
// ---------------------------------------------------------------------------

class ARToolKit5CameraConfiguration : public CameraConfiguration
{
public:
	ARToolKit5CameraConfiguration() : CameraConfiguration(), _loaded(false), _width(0), _height(0)
	{
		std::memset(&_wparam, 0, sizeof(_wparam));
		std::memset(&_cparam, 0, sizeof(_cparam));
	}

	using CameraConfiguration::setSize;

	virtual bool load(const std::string& filename)
	{
		std::string actual = osgDB::findDataFile(filename);
		if (actual.empty()) actual = filename;
		if (arParamLoad(actual.c_str(), 1, &_wparam) < 0)
		{
			osg::notify(osg::FATAL) << "osgART::ARToolKit5CameraConfiguration::load: can't load camera parameters from '"
				<< filename << "'." << std::endl;
			return false;
		}
		_loaded = true;
		if (_width > 0 && _height > 0) setSize(_width, _height);
		return true;
	}

	virtual void setSize(int width, int height)
	{
		_width = width;
		_height = height;
		if (!_loaded) return;

		arParamChangeSize(&_wparam, width, height, &_cparam);

		ARdouble projection[16];
		arglCameraFrustumRH(&_cparam,
			ARToolKit5Tracker::ARTOOLKIT5_DEFAULT_NEAR_PLANE,
			ARToolKit5Tracker::ARTOOLKIT5_DEFAULT_FAR_PLANE,
			projection);
		for (int i = 0; i < 16; ++i) _projection.ptr()[i] = projection[i];

		_distortion.set(_cparam.dist_factor[0], _cparam.dist_factor[1],
			_cparam.dist_factor[2], _cparam.dist_factor[3]);
	}

	virtual void undistort(double x, double y, double* u_x, double* u_y)
	{
		ARdouble ix = (ARdouble)x, iy = (ARdouble)y;
		if (_loaded && arParamObserv2Ideal(_cparam.dist_factor, (ARdouble)x, (ARdouble)y,
				&ix, &iy, _cparam.dist_function_version) < 0)
		{
			ix = (ARdouble)x; iy = (ARdouble)y;
		}
		*u_x = ix;
		*u_y = iy;
	}

	bool isLoaded() const { return _loaded; }
	bool isSized() const { return _loaded && _width > 0 && _height > 0; }
	ARParam& getARParam() { return _cparam; }

protected:
	virtual ~ARToolKit5CameraConfiguration() {}

private:
	ARParam _wparam;	// as loaded from file
	ARParam _cparam;	// resized to the video size
	bool _loaded;
	int _width, _height;
};

// ---------------------------------------------------------------------------
// tracker
// ---------------------------------------------------------------------------

ARToolKit5Tracker::ARToolKit5Tracker() : VisualTracker(),
	_pattHandle(0L), _paramLT(0L), _arHandle(0L), _ar3DHandle(0L), _luma(0L),
	_threshold(ARTOOLKIT5_DEFAULT_THRESHOLD),
	_autoThreshold(false),
	_useHistory(true),
	_warnedNoImage(false)
{
	_name = "ARToolKit5";

	char version[256] = { 0 };
	char* v = 0L;
	if (arGetVersion(&v) == 0 && v) { _version = v; free(v); }
	(void)version;

	_pattHandle = arPattCreateHandle();
	if (!_pattHandle)
		osg::notify(osg::FATAL) << "ARToolKit5Tracker: could not create pattern handle" << std::endl;
}

ARToolKit5Tracker::~ARToolKit5Tracker()
{
	// the targets reference the pattern handle: detach them before it goes
	for (TargetListType::iterator i = _targetList.begin(); i != _targetList.end(); ++i)
	{
		if (ARToolKit5SingleTarget* s = dynamic_cast<ARToolKit5SingleTarget*>(i->get())) s->detach();
		else if (ARToolKit5MultiTarget* m = dynamic_cast<ARToolKit5MultiTarget*>(i->get())) m->detach();
	}
	destroyHandles();
	if (_pattHandle) { arPattDeleteHandle(_pattHandle); _pattHandle = 0L; }
}

void ARToolKit5Tracker::setThreshold(int thresh)
{
	_threshold = osg::clampBetween(thresh, 0, 255);
	if (_arHandle) arSetLabelingThresh(_arHandle, _threshold);
}

void ARToolKit5Tracker::setAutoThreshold(bool automatic)
{
	_autoThreshold = automatic;
	if (_arHandle)
		arSetLabelingThreshMode(_arHandle, _autoThreshold ?
			AR_LABELING_THRESH_MODE_AUTO_OTSU : AR_LABELING_THRESH_MODE_MANUAL);
}

CameraConfiguration* ARToolKit5Tracker::getOrCreateCameraConfiguration()
{
	if (!_cameraConfiguration.valid())
		_cameraConfiguration = new ARToolKit5CameraConfiguration();
	return _cameraConfiguration.get();
}

int ARToolKit5Tracker::getARPixelFormatForImage(const osg::Image& image)
{
	switch (image.getPixelFormat())
	{
		case GL_RGBA:     if (image.getDataType() == GL_UNSIGNED_BYTE) return AR_PIXEL_FORMAT_RGBA; break;
		case GL_ABGR_EXT: if (image.getDataType() == GL_UNSIGNED_BYTE) return AR_PIXEL_FORMAT_ABGR; break;
		case GL_BGRA:     if (image.getDataType() == GL_UNSIGNED_BYTE) return AR_PIXEL_FORMAT_BGRA; break;
		case GL_RGB:      if (image.getDataType() == GL_UNSIGNED_BYTE) return AR_PIXEL_FORMAT_RGB;  break;
		case GL_BGR:      if (image.getDataType() == GL_UNSIGNED_BYTE) return AR_PIXEL_FORMAT_BGR;  break;
		case GL_LUMINANCE:if (image.getDataType() == GL_UNSIGNED_BYTE) return AR_PIXEL_FORMAT_MONO; break;
		default: break;
	}
	return AR_PIXEL_FORMAT_INVALID;
}

bool ARToolKit5Tracker::createHandles(int width, int height, int arPixelFormat)
{
	destroyHandles();

	ARToolKit5CameraConfiguration* cam =
		static_cast<ARToolKit5CameraConfiguration*>(getOrCreateCameraConfiguration());
	if (!cam->isLoaded())
	{
		osg::notify(osg::FATAL) << "ARToolKit5Tracker: camera parameters must be loaded before the image is set" << std::endl;
		return false;
	}
	if (!cam->isSized()) cam->setSize(width, height);

	_paramLT = arParamLTCreate(&cam->getARParam(), AR_PARAM_LT_DEFAULT_OFFSET);
	if (!_paramLT) return false;

	_arHandle = arCreateHandle(_paramLT);
	if (!_arHandle) { destroyHandles(); return false; }

	if (arSetPixelFormat(_arHandle, (AR_PIXEL_FORMAT)arPixelFormat) < 0 ||
		arSetPatternDetectionMode(_arHandle, AR_TEMPLATE_MATCHING_COLOR) < 0 ||
		arSetLabelingThresh(_arHandle, _threshold) < 0 ||
		arPattAttach(_arHandle, _pattHandle) < 0)
	{
		osg::notify(osg::FATAL) << "ARToolKit5Tracker: could not configure the ARToolKit handle" << std::endl;
		destroyHandles();
		return false;
	}
	if (_autoThreshold)
		arSetLabelingThreshMode(_arHandle, AR_LABELING_THRESH_MODE_AUTO_OTSU);

	_ar3DHandle = ar3DCreateHandle(&cam->getARParam());
	_luma = arVideoLumaInit(width, height, (AR_PIXEL_FORMAT)arPixelFormat);
	if (!_ar3DHandle || !_luma) { destroyHandles(); return false; }

	return true;
}

void ARToolKit5Tracker::destroyHandles()
{
	if (_luma) arVideoLumaFinal(&_luma);
	if (_ar3DHandle) ar3DDeleteHandle(&_ar3DHandle);
	if (_arHandle)
	{
		// the pattern handle stays alive: it is owned by the tracker
		arPattDetach(_arHandle);
		arDeleteHandle(_arHandle);
		_arHandle = 0L;
	}
	if (_paramLT) arParamLTFree(&_paramLT);
}

void ARToolKit5Tracker::setImage(osg::Image* image, bool useInternalVideo)
{
	if (!image)
	{
		osg::notify(osg::WARN) << "osgART::ARToolKit5Tracker::setImage() called with NULL image" << std::endl;
		return;
	}

	VisualTracker::setImage(image, useInternalVideo);

	const int arPixelFormat = getARPixelFormatForImage(*image);
	if (arPixelFormat == AR_PIXEL_FORMAT_INVALID)
	{
		osg::notify(osg::FATAL) << "osgART::ARToolKit5Tracker::setImage() unsupported image pixel format" << std::endl;
		return;
	}

	getOrCreateCameraConfiguration()->setSize(*image);
	createHandles(image->s(), image->t(), arPixelFormat);
}

bool ARToolKit5Tracker::init()
{
	if (!_arHandle && _imagesource.valid())
	{
		const int pf = getARPixelFormatForImage(*_imagesource);
		if (pf != AR_PIXEL_FORMAT_INVALID)
			return createHandles(_imagesource->s(), _imagesource->t(), pf);
		return false;
	}
	return true;
}

bool ARToolKit5Tracker::close(bool)
{
	destroyHandles();
	return true;
}

Target* ARToolKit5Tracker::addTarget(const std::string& config)
{
	std::vector<std::string> tokens = tokenize(config, ";");
	if (tokens.size() < 2)
	{
		osg::notify(osg::WARN) << "ARToolKit5Tracker: invalid configuration string (too few tokens)" << std::endl;
		return 0L;
	}

	if (tokens[0] == "single")
	{
		if (tokens.size() < 5)
		{
			osg::notify(osg::WARN) << "ARToolKit5Tracker: invalid configuration string for a single target" << std::endl;
			return 0L;
		}
		double center[2] = { atof(tokens[3].c_str()), atof(tokens[4].c_str()) };
		const double size = atof(tokens[2].c_str());

		osg::ref_ptr<ARToolKit5SingleTarget> target = new ARToolKit5SingleTarget();
		if (!target->initialise(_pattHandle, tokens[1], size, center)) return 0L;
		_targetList.push_back(target.get());
		return target.get();
	}

	if (tokens[0] == "multi")
	{
		osg::ref_ptr<ARToolKit5MultiTarget> target = new ARToolKit5MultiTarget();
		if (!target->initialise(_pattHandle, tokens[1])) return 0L;
		_targetList.push_back(target.get());
		return target.get();
	}

	osg::notify(osg::WARN) << "ARToolKit5Tracker: unknown target type '" << tokens[0] << "'" << std::endl;
	return 0L;
}

void ARToolKit5Tracker::removeTarget(Target* target)
{
	if (ARToolKit5SingleTarget* s = dynamic_cast<ARToolKit5SingleTarget*>(target))
	{
		s->setActive(false);
		if (_pattHandle && s->getPatternID() >= 0) arPattFree(_pattHandle, s->getPatternID());
		s->detach();
	}
	else if (ARToolKit5MultiTarget* m = dynamic_cast<ARToolKit5MultiTarget*>(target))
	{
		m->setActive(false);
		m->detach();
	}
	VisualTracker::removeTarget(target);
}

bool ARToolKit5Tracker::update(osg::NodeVisitor* nv)
{
	const osg::FrameStamp* framestamp = nv ? nv->getFrameStamp() : 0L;

	if (!_imagesource.valid())
	{
		if (!_warnedNoImage)
			osg::notify(osg::WARN) << "ARToolKit5Tracker: no connected image source for the tracker" << std::endl;
		_warnedNoImage = true;
		return false;
	}
	if (!_arHandle || !_imagesource->valid()) return false;

	// only track new frames
	if (_imagesource->getModifiedCount() == _modifiedCount) return false;
	_modifiedCount = _imagesource->getModifiedCount();

	osg::Timer t; t.setStartTick();

	AR2VideoBufferT frame;
	std::memset(&frame, 0, sizeof(frame));
	frame.buff = _imagesource->data();
	frame.buffLuma = arVideoLuma(_luma, _imagesource->data());
	frame.fillFlag = 1;

	if (arDetectMarker(_arHandle, &frame) < 0)
	{
		osg::notify(osg::FATAL) << "ARToolKit5Tracker: error detecting targets in image." << std::endl;
		return false;
	}

	if (framestamp && _stats.valid())
		_stats->setAttribute(framestamp->getFrameNumber(), "arDetectTarget time taken", t.time_m());

	ARMarkerInfo* markers = arGetMarker(_arHandle);
	const int markerCount = arGetMarkerNum(_arHandle);

	if (osg::isNotifyEnabled(osg::DEBUG_INFO))
	{
		osg::notify(osg::DEBUG_INFO) << "ARToolKit5Tracker: " << markerCount << " pattern candidates";
		for (int k = 0; k < markerCount; ++k)
			osg::notify(osg::DEBUG_INFO) << " [id " << markers[k].id << " cf " << markers[k].cf
				<< " idPatt " << markers[k].idPatt << " cfPatt " << markers[k].cfPatt << "]";
		osg::notify(osg::DEBUG_INFO) << std::endl;
	}

	for (TargetListType::iterator i = _targetList.begin(); i != _targetList.end(); ++i)
	{
		if (ARToolKit5SingleTarget* single = dynamic_cast<ARToolKit5SingleTarget*>(i->get()))
		{
			int best = -1;
			for (int k = 0; k < markerCount; ++k)
			{
				if (markers[k].id != single->getPatternID()) continue;
				if (best == -1 || markers[best].cf < markers[k].cf) best = k;
			}
			single->update(best >= 0 ? &markers[best] : 0L, _ar3DHandle, _useHistory);
		}
		else if (ARToolKit5MultiTarget* multi = dynamic_cast<ARToolKit5MultiTarget*>(i->get()))
		{
			multi->update(markers, markerCount, _ar3DHandle);
		}
	}
	return true;
}

} // namespace osgART
