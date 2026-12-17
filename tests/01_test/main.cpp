
#include "main.h"

#include <motor/demo/the_app/the_app.h>
#include <motor/demo/scene/dummy_scene.hpp>
#include <motor/demo/scene/stalled_scene.hpp>


#include <motor/application/carrier.h>
#include <motor/platform/global.h>

using namespace demos;

// tests defered scene. so a current scene is 
// cycling though a certain time range, so a loading
// scene would be possible, or the next scene is 
// defered until the it is loaded properly. 
int main( int argc, char ** argv )
{
    std::srand( 127439126 );

    using namespace motor::core::types;

    motor::demo::the_app_mtr_t app = nullptr;

    // init scenes
    {
        motor::demo::scene_manager_t sm;
#if 1
        {
            motor::demo::scene_manager_t::add_scene_data asd;
            asd.sptr = motor::shared( motor::demo::dummy_scene( "Dummy scene 1" ) );

            sm.add_scene( std::move( asd ) );
        }
#endif

#if 1
        {
            motor::demo::scene_manager_t::add_scene_data asd;
            asd.sptr = motor::shared( motor::demo::dummy_scene( "Dummy scene 2" ) );

            sm.add_scene( std::move( asd ) );
        }
#endif

#if 1
        {
            motor::demo::scene_manager_t::add_scene_data asd;
            asd.sptr = motor::shared( motor::demo::stalled_scene( "Defered scene 3" ) );

            sm.add_scene( std::move( asd ) );
        }
#endif

#if 1
        {
            motor::demo::scene_manager_t::add_scene_data asd;
            asd.sptr = motor::shared( motor::demo::dummy_scene( "Dummy scene 4" ) );

            sm.add_scene( std::move( asd ) );
        }
#endif

        app = motor::shared( motor::demo::the_app( motor::io::path_t( DATAPATH ), std::move( sm ) ) );
    }

    motor::application::carrier_mtr_t carrier =
        motor::platform::global_t::create_carrier( motor::move( app ) );

    auto const ret = carrier->exec();

    motor::memory::release_ptr( carrier );

    motor::io::global::deinit();
    motor::concurrent::global::deinit();
    motor::log::global::deinit();

    motor::memory::global::dump_to_std();

    return ret;
}
