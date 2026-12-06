cmake_minimum_required(VERSION 3.16)
project(dotimage-obs VERSION 0.1.0 LANGUAGES C)

find_package(libobs REQUIRED)

add_library(dotimage-obs MODULE src/dotimage-filter.c)
target_link_libraries(dotimage-obs PRIVATE OBS::libobs)
target_compile_definitions(dotimage-obs PRIVATE DOTIMAGE_VERSION="${PROJECT_VERSION}")
set_target_properties(dotimage-obs PROPERTIES PREFIX "" C_STANDARD 11)
target_compile_options(dotimage-obs PRIVATE -Wall -Wextra)

# Lays the plugin out the way OBS looks for it in a user's plugins folder:
#   <prefix>/dotimage-obs/bin/64bit/dotimage-obs.so and <prefix>/dotimage-obs/data/...
install(TARGETS dotimage-obs LIBRARY DESTINATION dotimage-obs/bin/64bit)
install(DIRECTORY data/ DESTINATION dotimage-obs/data)

# A windowless check: loads the plugin in libobs, puts the filter on a picture or video, saves what comes out.
add_executable(render-check EXCLUDE_FROM_ALL test/render_check.c)
target_link_libraries(render-check PRIVATE OBS::libobs X11)
