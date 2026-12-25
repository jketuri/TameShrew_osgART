# Locate ARToolKit 5 (libAR, libARvideo).
#
# Hints:  ARTOOLKIT5_ROOT (cmake variable or environment variable) pointing at
#         either an install prefix (include/AR/ar.h, lib/libAR.a) or at the
#         source tree of TameShrew_ARToolKit5 after it was built.
#
# Defines: ARTOOLKIT5_FOUND, ARTOOLKIT5_INCLUDE_DIRS, ARTOOLKIT5_LIBRARIES
#
# The libraries are usually static; they have to be built position independent
# (the CMakeLists.txt of TameShrew_ARToolKit5 does this) to be linked into the
# osgART plugin module.

set(_AR5_HINTS ${ARTOOLKIT5_ROOT} $ENV{ARTOOLKIT5_ROOT} /opt/artoolkit5 /usr/local)

find_path(ARTOOLKIT5_INCLUDE_DIR AR/ar.h
	HINTS ${_AR5_HINTS} PATH_SUFFIXES include)
find_library(ARTOOLKIT5_LIBAR NAMES AR
	HINTS ${_AR5_HINTS} PATH_SUFFIXES .)
find_library(ARTOOLKIT5_LIBARVIDEO NAMES ARvideo
	HINTS ${_AR5_HINTS} PATH_SUFFIXES .)
message(ARTOOLKIT5_INCLUDE_DIR=${ARTOOLKIT5_INCLUDE_DIR})
message(ARTOOLKIT5_LIBAR=${ARTOOLKIT5_LIBAR})
message(ARTOOLKIT5_LIBARVIDEO=${ARTOOLKIT5_LIBARVIDEO})


set(_AR5_EXTRA m pthread)
find_package(ZLIB QUIET)
if(ZLIB_FOUND)
	list(APPEND _AR5_EXTRA ${ZLIB_LIBRARIES})
endif()
find_package(JPEG QUIET)
if(JPEG_FOUND)
	list(APPEND _AR5_EXTRA ${JPEG_LIBRARIES})
endif()
find_library(ARTOOLKIT5_UDEV udev)
if(ARTOOLKIT5_UDEV)
	list(APPEND _AR5_EXTRA ${ARTOOLKIT5_UDEV})
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(ARToolKit5 DEFAULT_MSG
	ARTOOLKIT5_INCLUDE_DIR ARTOOLKIT5_LIBAR ARTOOLKIT5_LIBARVIDEO)

if(ARTOOLKIT5_FOUND)
	set(ARTOOLKIT5_INCLUDE_DIRS ${ARTOOLKIT5_INCLUDE_DIR})
	# link order matters for static libraries: video depends on AR
	set(ARTOOLKIT5_LIBRARIES ${ARTOOLKIT5_LIBARVIDEO} ${ARTOOLKIT5_LIBAR} ${_AR5_EXTRA})
endif()
mark_as_advanced(ARTOOLKIT5_INCLUDE_DIR ARTOOLKIT5_LIBAR ARTOOLKIT5_LIBARVIDEO ARTOOLKIT5_UDEV)
