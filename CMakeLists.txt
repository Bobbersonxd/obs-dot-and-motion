cmake_minimum_required(VERSION 3.28...3.30)

# Build setup from OBS's plugin template (cmake/): on Windows and macOS it downloads the OBS sources and
# OBS's pre-built dependencies named in buildspec.json; on Linux it uses the system's OBS development files.
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version} LANGUAGES C)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE src/plugin.c src/common.c src/listen.c src/dotimage-filter.c src/motion-trail.c src/glow.c
  src/echo.c src/outline.c src/colour-map.c src/reveal.c
  src/strobe.c src/heat.c src/push.c src/fly.c src/smoke.c src/sparks.c src/sound.c src/trigger.c src/pop.c src/avatar.c src/censor.c src/dot-transition.c src/spiro.c)
find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE DAM_VERSION="${PLUGIN_VERSION}")

if(OS_LINUX)
  # Linux: lay the plugin out the way OBS looks for it in a user's plugins folder:
  #   <prefix>/dot-and-motion/bin/64bit/dot-and-motion.so and <prefix>/dot-and-motion/data/...
  set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES PREFIX "")
  install(TARGETS ${CMAKE_PROJECT_NAME} LIBRARY DESTINATION ${CMAKE_PROJECT_NAME}/bin/64bit)
  install(DIRECTORY data/ DESTINATION ${CMAKE_PROJECT_NAME}/data)
else()
  # Windows: <prefix>/dot-and-motion/bin/64bit/dot-and-motion.dll + data; macOS: dot-and-motion.plugin bundle
  set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
endif()

# A windowless check: loads the plugin in libobs, puts filters on a picture or video, saves what comes out.
add_executable(render-check EXCLUDE_FROM_ALL test/render_check.c)
target_link_libraries(render-check PRIVATE OBS::libobs)
if(OS_LINUX)
  target_link_libraries(render-check PRIVATE X11)
endif()
