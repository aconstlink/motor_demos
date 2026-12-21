
set( app_name 00_demo )



set( scenes 
    "scenes/00_intro_scene/00_intro_scene.h"
    "scenes/01_scene_planet/01_scene_planet.h"
    "scenes/01_scene_planet/orbit.hpp"
    "scenes/01_scene_planet/satellite.hpp"
    "scenes/02_scene/02_scene.h"
    "scenes/03_outro_scene/03_outro_scene.h"
)

set( sources
    "main.h"
    "main.cpp"

    ${scenes}
    
    )

motor_vs_src_dir( sources )

add_executable( ${app_name} ${sources} ) 
target_link_libraries( ${app_name} 
      PUBLIC motor::demo
      PUBLIC motor::io 
      PUBLIC motor::concurrent 
      PUBLIC motor::memory
      PUBLIC motor::application
      PUBLIC motor::graphics
      PUBLIC motor::platform
      PUBLIC motor::gfx
      PUBLIC motor::property
      PUBLIC motor::format
      )

    set_target_properties( ${app_name} PROPERTIES FOLDER "demos" )

    set( data_path ${CMAKE_CURRENT_LIST_DIR} ) 
    target_compile_definitions( ${app_name} PUBLIC -DDATAPATH="${data_path}")

install( TARGETS ${app_name} EXPORT suites-targets 
   RUNTIME DESTINATION bin )


