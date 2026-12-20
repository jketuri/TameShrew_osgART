#include "ARToolKit5Targets"

#include <osg/Notify>
#include <osg/Matrix>
#include <osgDB/FileUtils>

namespace osgART {

namespace {
	osg::Matrix toOsgMatrix(const ARdouble para[3][4], double scale, const double center[2])
	{
		ARdouble modelView[16];
		arglCameraViewRH(para, modelView, scale);
		osg::Matrixd m;
		for (int i = 0; i < 16; ++i) m.ptr()[i] = modelView[i];
		// ARToolKit5 always puts the pattern origin in the pattern centre;
		// apply the optional offset that the ARToolKit 2 style config allowed.
		if (center && (center[0] != 0.0 || center[1] != 0.0))
			m = osg::Matrixd::translate(-center[0], -center[1], 0.0) * m;
		return m;
	}
}

// ---------------------------------------------------------------- single

ARToolKit5SingleTarget::ARToolKit5SingleTarget() : Target(),
	_pattHandle(0L), _pattId(-1), _pattWidth(80.0), _initialData(false)
{
	_pattCenter[0] = _pattCenter[1] = 0.0;
	for (int i = 0; i < 3; ++i) for (int j = 0; j < 4; ++j) _pattTrans[i][j] = 0;
}

bool ARToolKit5SingleTarget::initialise(ARPattHandle* pattHandle,
	const std::string& pattFile, double width, double center[2])
{
	if (_pattId >= 0)
	{
		osg::notify(osg::WARN) << "ARToolKit5SingleTarget: already initialised." << std::endl;
		return false;
	}
	std::string actual = osgDB::findDataFile(pattFile);
	if (actual.empty() || !osgDB::fileExists(actual))
	{
		osg::notify(osg::WARN) << "ARToolKit5SingleTarget: cannot find pattern file: " << pattFile << std::endl;
		return false;
	}
	_pattHandle = pattHandle;
	_pattId = arPattLoad(_pattHandle, actual.c_str());
	if (_pattId < 0)
	{
		osg::notify(osg::WARN) << "ARToolKit5SingleTarget: error loading pattern file: " << pattFile << std::endl;
		return false;
	}
	_pattWidth = width;
	_pattCenter[0] = center[0];
	_pattCenter[1] = center[1];
	setName(pattFile);
	setActive(false);
	_valid = false;
	return true;
}

void ARToolKit5SingleTarget::setActive(bool a)
{
	_active = a;
	if (!_pattHandle || _pattId < 0) return;
	if (_active) arPattActivate(_pattHandle, _pattId);
	else arPattDeactivate(_pattHandle, _pattId);
}

void ARToolKit5SingleTarget::update(ARMarkerInfo* markerInfo, AR3DHandle* ar3DHandle, bool useHistory)
{
	if (!_active || !markerInfo || !ar3DHandle)
	{
		_valid = false;
		_initialData = false; // pose history is stale once the target is lost
		return;
	}

	if (useHistory && _initialData)
		arGetTransMatSquareCont(ar3DHandle, markerInfo, _pattTrans, _pattWidth, _pattTrans);
	else
	{
		arGetTransMatSquare(ar3DHandle, markerInfo, _pattWidth, _pattTrans);
		_initialData = true; // history needs one initial pose first
	}

	_valid = true;
	_confidence = (float)markerInfo->cf;
	updateTransform(toOsgMatrix(_pattTrans, 1.0, _pattCenter));
}

// ----------------------------------------------------------------- multi

ARToolKit5MultiTarget::ARToolKit5MultiTarget() : Target(), _pattHandle(0L), _multi(0L)
{
}

ARToolKit5MultiTarget::~ARToolKit5MultiTarget()
{
	// the patterns belong to the tracker's ARPattHandle; only the config is ours
	if (_multi) arMultiFreeConfig(_multi);
}

bool ARToolKit5MultiTarget::initialise(ARPattHandle* pattHandle, const std::string& multiFile)
{
	std::string actual = osgDB::findDataFile(multiFile);
	if (actual.empty() || !osgDB::fileExists(actual))
	{
		osg::notify(osg::WARN) << "ARToolKit5MultiTarget: cannot find config file: " << multiFile << std::endl;
		return false;
	}
	_pattHandle = pattHandle;
	_multi = arMultiReadConfigFile(actual.c_str(), pattHandle);
	if (!_multi)
	{
		osg::notify(osg::WARN) << "ARToolKit5MultiTarget: error reading multi-marker config: " << multiFile << std::endl;
		return false;
	}
	setName(multiFile);
	_valid = false;
	return true;
}

void ARToolKit5MultiTarget::setActive(bool a)
{
	_active = a;
	if (!_multi || !_pattHandle) return;
	for (int i = 0; i < _multi->marker_num; ++i)
	{
		const int patt = _multi->marker[i].patt_id;
		if (patt < 0) continue;
		if (_active) arPattActivate(_pattHandle, patt);
		else arPattDeactivate(_pattHandle, patt);
	}
}

void ARToolKit5MultiTarget::update(ARMarkerInfo* markerInfo, int markerCount, AR3DHandle* ar3DHandle)
{
	if (!_active || !_multi || !ar3DHandle || markerCount <= 0)
	{
		_valid = false;
		return;
	}
	if (arGetTransMatMultiSquare(ar3DHandle, markerInfo, markerCount, _multi) < 0 || !_multi->prevF)
	{
		_valid = false;
		return;
	}
	_valid = true;
	_confidence = 1.0f;
	updateTransform(toOsgMatrix(_multi->trans, 1.0, 0L));
}

} // namespace osgART
