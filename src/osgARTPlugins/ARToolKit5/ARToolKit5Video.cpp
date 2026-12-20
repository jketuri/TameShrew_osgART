#include "ARToolKit5Video"

#include <cstring>

using namespace osgART;

#ifndef GL_ABGR_EXT
#  define GL_ABGR_EXT 0x8000
#endif

ARToolKit5Video::ARToolKit5Video() : osgART::Video(),
	_video(0L),
	_capturing(false),
	_arPixelFormat(AR_PIXEL_FORMAT_INVALID),
	_frameBytes(0)
{
	// ARToolKit delivers frames top-down, OpenGL expects bottom-up
	_verticalFlip = true;
}

ARToolKit5Video::ARToolKit5Video(const ARToolKit5Video &, const osg::CopyOp&) : osgART::Video(),
	_video(0L),
	_capturing(false),
	_arPixelFormat(AR_PIXEL_FORMAT_INVALID),
	_frameBytes(0)
{
}

ARToolKit5Video::~ARToolKit5Video()
{
	close();
}

ARToolKit5Video& ARToolKit5Video::operator=(const ARToolKit5Video &)
{
	return *this;
}

bool ARToolKit5Video::getGLPixelFormat(int arPixelFormat, GLint *internalformat_GL,
	GLenum *format_GL, GLenum *type_GL, size_t *bytesPerPixel)
{
	switch (arPixelFormat) {
		case AR_PIXEL_FORMAT_RGB:
			*internalformat_GL = GL_RGB;  *format_GL = GL_RGB;
			*type_GL = GL_UNSIGNED_BYTE;  *bytesPerPixel = 3; break;
		case AR_PIXEL_FORMAT_BGR:
			*internalformat_GL = GL_RGB;  *format_GL = GL_BGR;
			*type_GL = GL_UNSIGNED_BYTE;  *bytesPerPixel = 3; break;
		case AR_PIXEL_FORMAT_RGBA:
			*internalformat_GL = GL_RGBA; *format_GL = GL_RGBA;
			*type_GL = GL_UNSIGNED_BYTE;  *bytesPerPixel = 4; break;
		case AR_PIXEL_FORMAT_BGRA:
			*internalformat_GL = GL_RGBA; *format_GL = GL_BGRA;
			*type_GL = GL_UNSIGNED_BYTE;  *bytesPerPixel = 4; break;
		case AR_PIXEL_FORMAT_ABGR:
			*internalformat_GL = GL_RGBA; *format_GL = GL_ABGR_EXT;
			*type_GL = GL_UNSIGNED_BYTE;  *bytesPerPixel = 4; break;
		case AR_PIXEL_FORMAT_MONO:
			*internalformat_GL = GL_LUMINANCE8; *format_GL = GL_LUMINANCE;
			*type_GL = GL_UNSIGNED_BYTE;  *bytesPerPixel = 1; break;
		default:
			return false;
	}
	return true;
}

bool ARToolKit5Video::init()
{
	if (_video) return true;

	std::string config;
	if (_videoConfiguration.valid()) config = _videoConfiguration->config;

	_video = ar2VideoOpen(config.c_str());
	if (!_video)
	{
		osg::notify(osg::FATAL) << "osgART::ARToolKit5Video::init() ar2VideoOpen failed for configuration '"
			<< config << "'" << std::endl;
		return false;
	}

	int xsize = 0, ysize = 0;
	if (ar2VideoGetSize(_video, &xsize, &ysize) < 0 || xsize <= 0 || ysize <= 0)
	{
		osg::notify(osg::FATAL) << "osgART::ARToolKit5Video::init() could not get the video size" << std::endl;
		ar2VideoClose(_video);
		_video = 0L;
		return false;
	}

	_arPixelFormat = ar2VideoGetPixelFormat(_video);

	GLint internalFormat; GLenum format, type; size_t bpp;
	if (!getGLPixelFormat(_arPixelFormat, &internalFormat, &format, &type, &bpp))
	{
		osg::notify(osg::FATAL) << "osgART::ARToolKit5Video::init() unsupported ARToolKit pixel format "
			<< _arPixelFormat << std::endl;
		ar2VideoClose(_video);
		_video = 0L;
		return false;
	}
	_frameBytes = size_t(xsize) * size_t(ysize) * bpp;

	osg::notify(osg::INFO) << "osgART::ARToolKit5Video::init() video size " << xsize << " x " << ysize << std::endl;

	if (!_videoConfiguration.valid()) _videoConfiguration = new VideoConfiguration;
	_videoConfiguration->selectedWidth = xsize;
	_videoConfiguration->selectedHeight = ysize;

	_videoStreamList.clear();
	osg::ref_ptr<osgART::VideoStream> stream = new osgART::VideoStream();
	stream->allocateImage(xsize, ysize, 1, format, type, 1);
	stream->setInternalTextureFormat(internalFormat);
	stream->setDataVariance(osg::Object::DYNAMIC);
	// ARToolKit delivers rows top-down
	stream->setOrigin(osg::Image::TOP_LEFT);
	_videoStreamList.push_back(stream);

	return true;
}

bool ARToolKit5Video::close(bool /*waitForThread*/)
{
	if (_video)
	{
		stop();
		ar2VideoClose(_video);
		_video = 0L;
	}
	return true;
}

bool ARToolKit5Video::start()
{
	if (!_video) return false;
	if (!_capturing)
	{
		if (ar2VideoCapStart(_video) != 0)
		{
			osg::notify(osg::FATAL) << "osgART::ARToolKit5Video::start() ar2VideoCapStart failed" << std::endl;
			return false;
		}
		_capturing = true;
	}
	if (!_videoStreamList.empty()) _videoStreamList[0]->play();
	return true;
}

bool ARToolKit5Video::stop()
{
	if (_video && _capturing)
	{
		ar2VideoCapStop(_video);
		_capturing = false;
	}
	if (!_videoStreamList.empty()) _videoStreamList[0]->pause();
	return true;
}

bool ARToolKit5Video::update(osg::NodeVisitor* nv)
{
	OpenThreads::ScopedLock<OpenThreads::Mutex> lock(this->getMutex());

	if (!_video || !_capturing || _videoStreamList.empty()) return false;

	osg::Timer t; t.setStartTick();

	AR2VideoBufferT* frame = ar2VideoGetImage(_video);
	if (!frame || !frame->buff) return false; // no new frame yet

	osg::Image* image = _videoStreamList[0].get();
	const size_t n = std::min(_frameBytes, (size_t)image->getTotalSizeInBytes());
	std::memcpy(image->data(), frame->buff, n);
	image->dirty();

	if (nv && _stats.valid())
	{
		const osg::FrameStamp *framestamp = nv->getFrameStamp();
		if (framestamp)
			_stats->setAttribute(framestamp->getFrameNumber(), "Capture time taken", t.time_m());
	}
	return true;
}

osgART::PluginProxy<ARToolKit5Video> g_artoolkit5video("osgart_video_artoolkit5");
