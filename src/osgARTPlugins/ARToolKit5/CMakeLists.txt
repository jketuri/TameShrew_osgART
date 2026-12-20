set(module_name osgart_artoolkit5)

option(OSGART_BUILD_PLUGIN_ARTOOLKIT5 "Build the plugin for ARToolKit 5.x (TameShrew_ARToolKit5)" OFF)

if(OSGART_BUILD_PLUGIN_ARTOOLKIT5)

	find_package(ARToolKit5 REQUIRED)

	include_directories(${CMAKE_CURRENT_SOURCE_DIR} ${ARTOOLKIT5_INCLUDE_DIRS})

	set(SRCS
		Main.cpp
		ARToolKit5Tracker.cpp
		ARToolKit5Targets.cpp
		ARToolKit5Video.cpp
	)

	set(HDRS
		${CMAKE_CURRENT_SOURCE_DIR}/ARToolKit5Globals
		${CMAKE_CURRENT_SOURCE_DIR}/ARToolKit5Tracker
		${CMAKE_CURRENT_SOURCE_DIR}/ARToolKit5Targets
		${CMAKE_CURRENT_SOURCE_DIR}/ARToolKit5Video
	)

	set_source_files_properties(${HDRS} PROPERTIES HEADER_FILE_ONLY TRUE)

	source_group("Header Files" FILES ${HDRS})
	source_group("Source Files" FILES ${SRCS})

	add_library(${module_name} MODULE ${SRCS} ${HDRS})

	set_target_properties(${module_name} PROPERTIES
		POSITION_INDEPENDENT_CODE TRUE
		PREFIX ""
		PROJECT_LABEL "Plugin ${module_name}")

	target_link_libraries(${module_name}
		${OPENSCENEGRAPH_LIBRARIES}
		${ARTOOLKIT5_LIBRARIES}
		osgART
	)

	install_osgart_plugin(${module_name})

endif()
