#pragma once

#include <cmath>

#include <motor/demo/scene/iscene.h>
#include <motor/demo/scene/loader.hpp>

#include <motor/scene/node/logic_group.h>
#include <motor/scene/component/animation/animation_controller.h>
#include <motor/scene/component/name_component.hpp>
#include <motor/scene/component/graphics/render_settings_component.hpp>
#include <motor/scene/component/trafo3d_component.h>

#include <motor/scene/visitor/trafo_visitor.h>
#include <motor/scene/visitor/for_each_node_visitor.hpp>
#include <motor/scene/visitor/light_collector_visitor.hpp>
#include <motor/scene/visitor/graphics/render_visitor.h>
#include <motor/scene/visitor/graphics/light_pass_render_visitor.h>
#include <motor/scene/visitor/variable_update_visitor.hpp>
#include <motor/scene/visitor/camera_collector_visitor.hpp>
#include <motor/scene/visitor/graphics/connect_msl_slot_visitor.hpp>
#include <motor/scene/visitor/graphics/debug_graphics_visitor.hpp>
#include <motor/scene/visitor/graphics/add_msl_to_set_visitor.hpp>
#include <motor/scene/visitor/camera_collector_visitor.hpp>

#include <motor/wire/kit/trigger_filter_node.hpp>

#include <motor/collide/3d/transform.hpp>
#include <motor/graphics/state/render_states.h>

#include <motor/tool/imgui/canvas_2d.h>
#include <motor/tool/imgui/graph_viewer.h>
#include <motor/tool/imgui/graph_view_wire.h>

#include <motor/core/timed_state_machine.hpp>

#include <motor/format/global.h>
#include <motor/log/global.h>
#include <motor/memory/global.h>
#include <motor/concurrent/global.h>

#include <numbers>

/////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//
/////////////////////////////////////////////////////////////////////////////////////////////////////////////////
namespace demos
{

//*
//*
//*

class scene_01_planet : public motor::demo::iscene
{
    motor_this_typedefs( scene_01_planet );

  private:

    using os_float_t = motor::wire::output_slot< float_t >;
    using os_trafo_t = motor::wire::output_slot< motor::math::m3d::trafof_t >;

    os_float_t * _time = nullptr;
    os_float_t * _dt = nullptr;
    os_trafo_t * _scale_os = nullptr;

    motor::wire::time_node_mtr_t _gltf_time_node = nullptr; // from the importer
    motor::wire::inode_mtr_t _merger = nullptr;             // from the importer

    motor::wire::inode_mtr_t _start_node =
        motor::shared( motor::wire::funk_node_t( "start", []( motor::wire::funk_node_mtr_t ) {} ) );

    motor::wire::inode_mtr_t _end_node =
        motor::shared( motor::wire::funk_node_t( "end", []( motor::wire::funk_node_mtr_t ) {} ) );

    struct kick_controller_data
    {
        motor::wire::trigger_filter_node_mtr_t kk;
        motor::hash_map< motor::string_t, size_t > name_to_function;
    };
    motor::vector< kick_controller_data > _kick_controllers;

    motor::wire::trigger_filter_node_mtr_t _time_trigger = nullptr;
    size_t _fid_zero_one = size_t( -1 );
    size_t _f1_pingpong = size_t( -1 );

    motor::wire::trigger_filter_node_mtr_t _kick_trigger = nullptr;
    size_t _kid_short_kick = size_t( -1 );

    motor::vector< motor::format::scene_item::animation_data > _animations;

    // 0: can start parallel work
    // 1: is in parallel work/has to wait for result
    // 2: can do serial work after parallel is done
    std::atomic< size_t > _update_sync = 0;

    // store all the wire nodes for easier destruction.
    motor::vector< motor::wire::inode_mtr_t > _node_dump;

  private: // graphcis/scene graph

    motor::graphics::state_object_mtr_t _light_so = nullptr;
    motor::graphics::state_object_mtr_t _root_so = nullptr;
    motor::graphics::state_object_mtr_t _final_so = nullptr;
    motor::scene::logic_group_mtr_t _root = nullptr;

    motor::scene::node_mtr_t _selected = nullptr;

    motor::collide::aabb3f_t _world_bounds;

  private: // dynamic satellite objects

    struct satellite_object
    {
        motor::string_t prefix;

        // attached to
        motor::scene::logic_group_mtr_t parent = nullptr;

        // the scene
        motor::scene::node_mtr_t root = nullptr;

        motor::wire::time_node_mtr_t gltf_node = nullptr;
        motor::wire::inode_mtr_t merger_node = nullptr;
        motor::format::scene_item::animations_t animations;
    };
    motor_typedef( satellite_object );
    motor::vector< satellite_object_t > _satellites;

    // describes the orbit
    struct orbit_path
    {
        enum class orbit_object_state
        {
            hidden,
            visible,
            appearing,
            disappearing,
            abort
        };

        enum class orbit_object_state_result
        {
            ok,
            stay,
            failed
        };

        motor::string_t name;

        // is an object attached
        size_t satellite_id = size_t( -1 );

        // if is_attached == true: time_point_ms == attached time point
        // if is_attached == false: time_point_ms == detached time point
        motor::math::time_ms_t time_point_ms = 0;

        using state_machine_t =
            motor::core::timed_state_machine< orbit_object_state, orbit_object_state_result >;

        state_machine_t tsm;

        bool_t has_satellite( void_t ) const noexcept
        {
            return satellite_id != size_t( -1 );
        }

        void_t init_transitions( void_t ) noexcept
        {
            // add states
            tsm.add_state( orbit_object_state::hidden, state_machine_t::time_ms_t( 0 ) );
            tsm.add_state( orbit_object_state::appearing, state_machine_t::time_ms_t( 1000 ) );
            tsm.add_state( orbit_object_state::visible, state_machine_t::time_ms_t( 5000 ) );
            tsm.add_state( orbit_object_state::disappearing, state_machine_t::time_ms_t( 1000 ) );
            tsm.add_state( orbit_object_state::abort, state_machine_t::time_ms_t( 0 ) );

            // add transitions
            tsm.add_transition( orbit_object_state::hidden, orbit_object_state::appearing,
                orbit_object_state_result::ok );
            tsm.add_transition( orbit_object_state::appearing, orbit_object_state::visible,
                orbit_object_state_result::ok );
            tsm.add_transition( orbit_object_state::visible, orbit_object_state::disappearing,
                orbit_object_state_result::ok );
            tsm.add_transition( orbit_object_state::disappearing, orbit_object_state::hidden,
                orbit_object_state_result::ok );

            // self transition
            tsm.add_transition( orbit_object_state::hidden, orbit_object_state::hidden,
                orbit_object_state_result::stay );
            tsm.add_transition( orbit_object_state::appearing, orbit_object_state::appearing,
                orbit_object_state_result::stay );
            tsm.add_transition( orbit_object_state::visible, orbit_object_state::visible,
                orbit_object_state_result::stay );
            tsm.add_transition( orbit_object_state::disappearing, orbit_object_state::disappearing,
                orbit_object_state_result::stay );

            tsm.add_transition( orbit_object_state::hidden, orbit_object_state::abort,
                orbit_object_state_result::failed );
            tsm.add_transition( orbit_object_state::appearing, orbit_object_state::abort,
                orbit_object_state_result::failed );
            tsm.add_transition( orbit_object_state::visible, orbit_object_state::abort,
                orbit_object_state_result::failed );
            tsm.add_transition( orbit_object_state::disappearing, orbit_object_state::abort,
                orbit_object_state_result::failed );

            tsm.add_transition( orbit_object_state::abort, orbit_object_state::hidden,
                orbit_object_state_result::ok );
        }
    };
    motor_typedef( orbit_path );
    motor::vector< orbit_path_t > _orbits = { { "orbit.01", size_t( -1 ), 0 } };

  private: // camera

    size_t _cam_id = size_t( -1 );
    motor::vector< std::pair< motor::string_t, motor::gfx::generic_camera_mtr_t > > _cameras;

    motor::scene::camera_collector_visitor_t _cc;

    motor::demo::loader::camera_sequence_t _cs;

  private: // shadow mapping

    motor::gfx::generic_camera_mtr_t _sun_cam = nullptr;

    // this is where the depth of the light source is rendered to.
    // rendered from the light perspective.
    motor::graphics::framebuffer_object_mtr_t _shadow_depth_fb = nullptr;
    motor::graphics::state_object_mtr_t _shadow_depth_so = nullptr;

    // this is the scenes' shadow render target. this is where every lights'
    // shadow is rendered to.
    // rendered from the viewer perspecitve.
    motor::graphics::framebuffer_object_mtr_t _shadow_accum_fb = nullptr;
    motor::graphics::state_object_mtr_t _shadow_accum_so = nullptr;

  private: // tool variables

    bool_t _render_normals = false;
    motor::gfx::primitive_render_3d_mtr_t _pr = nullptr;

    bool_t _draw_debug = false;

    motor::tool::imgui::canvas_2d_t _can;
    motor::tool::imgui::graph_viewer_t _gv;
    motor::tool::imgui::graph_view_wire_t _gvw;

  private: // io

    motor::io::monitor_mtr_t _gltf_mon = nullptr;

    // borrowed
    motor::io::database_mtr_t _db = nullptr;

    // borrowed
    motor::gfx::msl_manager_mtr_t _mmgr = nullptr;
    motor::gfx::msl_manager_mtr_t _own_mmgr = nullptr;

    size_t _reg0 = size_t( -1 );
    size_t _reg1 = size_t( -1 );

  private: // generel

    motor::scene::node_mtr_t _selected_node = nullptr;

  private: // shadow variables

    motor::wire::os_float_mtr_t _bias = motor::shared( motor::wire::os_float_t( 0.1f ) );
    motor::wire::os_float_mtr_t _light_intensity = motor::shared( motor::wire::os_float_t( 1.0f ) );

  public:

    scene_01_planet( motor::string_cref_t name ) noexcept : iscene( name, { 50000, 2000 } ) {}
    scene_01_planet( scene_01_planet const & ) = delete;
    scene_01_planet( scene_01_planet && rhv ) noexcept
        : iscene( std::move( rhv ) ), _gltf_mon( motor::move( rhv._gltf_mon ) ),
          _pr( motor::move( rhv._pr ) ), _start_node( motor::move( rhv._start_node ) ),
          _end_node( motor::move( rhv._end_node ) ), _bias( motor::move( rhv._bias ) ),
          _light_intensity( motor::move( rhv._light_intensity ) )
    {
        // @todo ...
    }
    virtual ~scene_01_planet( void_t ) noexcept
    {
        this_t::release_all_objects();
        motor::release( motor::move( _gltf_mon ) );

        motor::wire::release( motor::move( _start_node ) );
        motor::wire::release( motor::move( _end_node ) );

        motor::release( motor::move( _bias ) );
        motor::release( motor::move( _light_intensity ) );
    }

  public:

    //************************************************************************************
    virtual void_t on_init( motor::demo::iscene::on_init_data_in_t oid ) noexcept
    {
        _db = oid.db;
        _mmgr = oid.mmgr;
        _own_mmgr = motor::shared( motor::gfx::msl_manager_t( motor::share( _db ) ) );
        _gltf_mon = motor::shared( motor::io::monitor_t(), "gltf file monitor" );

        {
            _time = motor::shared( os_float_t( 0.0f ) );
            _dt = motor::shared( os_float_t( 0.0f ) );
            _scale_os = motor::shared( os_trafo_t() );
        }

        this_t::init_render_states();

        // load scene
        {
            auto const loc = motor::io::location_t( "01_scene_planet.scene.gltf" );
            this_t::reinit_everything( this_t::name(), loc, oid.mmgr );
            _db->attach( loc, motor::share( _gltf_mon ) );
        }

        {
            _pr = motor::shared( motor::gfx::primitive_render_3d_t() );
            _pr->init( "scene.01.prim_render" );
        }

        for( auto & o : _orbits )
        {
            o.satellite_id = size_t( -1 );
            o.time_point_ms = 0;
            o.tsm = orbit_path_t::state_machine_t{};
            o.init_transitions();
        }
    }

    //**********************************************************************************************
    void_t reinit_everything( motor::string_in_t prefix, motor::io::location_cref_t loc,
        motor::gfx::msl_manager_mtr_t mmgr ) noexcept
    {
        this_t::init_scene_from_file( prefix, loc, mmgr );
        this_t::init_components( prefix, mmgr );
        this_t::create_shadow_camera_and_framebuffer( prefix );
        this_t::init_msl_manager( prefix, mmgr );
        this_t::init_and_connect_nodes( prefix );
    }

    //**********************************************************************************************
    void_t init_object_from_file( motor::string_in_t prefix, motor::io::location_cref_t loc,
        motor::gfx::msl_manager_mtr_t mmgr ) noexcept
    {
        this_t::satellite_object_t so;
        so.prefix = prefix;

        motor::scene::logic_group_t root;
        root.add_component( motor::shared( motor::scene::name_component_t( prefix ) ) );

        // add imported scene
        {
            motor::scene::node_mtr_t imported_node = nullptr;

            // make importer ready
            {
                motor::format::module_registry_mtr_t mod_reg =
                    motor::format::global::register_default_modules(
                        motor::shared( motor::format::module_registry_t(), "mod registry" ) );

                // import the gltf asset.
                {
                    motor::property::property_sheet_t ps;
                    ps.add_property< motor::string_t >( "base_name", prefix );

                    auto * ret_item =
                        mod_reg->import_from( loc, _db, motor::shared( std::move( ps ) ) ).get();

                    if( auto * scene_item =
                            dynamic_cast< motor::format::scene_item_ptr_t >( ret_item );
                        scene_item != nullptr )
                    {
                        imported_node = motor::move( scene_item->root );

                        so.gltf_node = motor::move( scene_item->start_node );
                        so.merger_node = motor::move( scene_item->merger_node );
                        so.animations = std::move( scene_item->animations );
                    }
                    else
                    {
                        motor::log::global_t::critical( "Failed to load gltf file." );
                        std::exit( 1 );
                    }

                    ret_item->release();
                    motor::release( motor::move( ret_item ) );
                }

                motor::release( motor::move( mod_reg ) );
            }
            root.add_child( motor::move( imported_node ) );
        }

        so.root = motor::shared( std::move( root ) );

        _satellites.emplace_back( std::move( so ) );

#if 0
        {
            _gvw.build( _gv, so.gltf_node, motor::math::vec2f_t( 0.0f, 200.0f ) );
        }
#endif
    }

    //**********************************************************************************************
    void_t init_scene_from_file( motor::string_in_t prefix, motor::io::location_cref_t loc,
        motor::gfx::msl_manager_mtr_t mmgr ) noexcept
    {

#if 1
        {
            motor::format::module_registry_mtr_t mod_reg =
                motor::format::global::register_default_modules(
                    motor::shared( motor::format::module_registry_t(), "mod registry" ) );

            // release
            {
                motor::wire::release( motor::move( _gltf_time_node ) );
                motor::wire::release( motor::move( _merger ) );
                for( auto & csi : _cs )
                    motor::release( motor::move( csi.cam ) );
                _cs.clear();

                motor::release( motor::move( _root ) );
            }

            auto imported_data = motor::demo::loader::from_gltf( loc, prefix, mod_reg, _db );

            _gltf_time_node = motor::move( imported_data.gltf_time_node );
            _merger = motor::move( imported_data.merger );

            _start_node->then( motor::share( _gltf_time_node ) );
            _merger->then( motor::share( _end_node ) );

            _gltf_time_node->borrow_time_is()->connect( motor::share( _time ) );

            _root = motor::move( imported_data.root ) ;

            _animations = std::move( imported_data.animations ) ;
            _cs = std::move( imported_data.cam_sequence ) ;
        }

#else
        motor::scene::logic_group_t root;
        root.add_component( motor::shared( motor::scene::name_component_t( prefix ) ) );

        // add imported scene
        {
            motor::scene::node_mtr_t imported_node = nullptr;

            auto rs = motor::shared( motor::scene::logic_group_t() );

// for now, no render states in the scene graph.
// the base render states are set before the particular
// scene is rendered.
#if 0
                {
                    auto rsc =
                        motor::scene::render_settings_component_t( motor::share( _root_so ) );

                    rs->add_component( motor::shared( std::move( rsc ) ) );

                    rs->add_component(
                        motor::shared( motor::scene::name_component_t( "Render Settings" ) ) );
                }
#endif

            // make importer ready
            {
                motor::format::module_registry_mtr_t mod_reg =
                    motor::format::global::register_default_modules(
                        motor::shared( motor::format::module_registry_t(), "mod registry" ) );

                // import the gltf asset.
                {
                    motor::property::property_sheet_t ps;
                    ps.add_property< motor::string_t >( "base_name", prefix );

                    auto item = mod_reg->import_from( loc, _db, motor::shared( std::move( ps ) ) );

                    auto * ret_item = item.get();

                    if( auto * scene_item =
                            dynamic_cast< motor::format::scene_item_ptr_t >( ret_item );
                        scene_item != nullptr )
                    {
                        imported_node = motor::move( scene_item->root );

                        motor::wire::release( motor::move( _gltf_time_node ) );
                        motor::wire::release( motor::move( _merger ) );

                        _gltf_time_node = motor::move( scene_item->start_node );
                        _merger = motor::move( scene_item->merger_node );

                        _start_node->then( motor::share( _gltf_time_node ) );
                        _merger->then( motor::share( _end_node ) );

                        _gltf_time_node->borrow_time_is()->connect( motor::share( _time ) );

                        // camera sequence
                        {
                            for( auto & csi : _cs )
                                motor::release( motor::move( csi.cam ) );

                            _cs.clear();

                            for( auto & i : scene_item->camera_sequence )
                            {
                                this_t::camera_sequence_item csi;
                                csi.cam = motor::move( i.cam );
                                csi.start = i.start;
                                csi.end = i.end;
                                _cs.emplace_back( csi );
                            }
                        }

                        _animations = std::move( scene_item->animations );
                    }
                    else
                    {
                        motor::log::global_t::critical( "Failed to load gltf file." );
                        std::exit( 1 );
                    }

                    ret_item->release();
                    motor::release( motor::move( ret_item ) );
                }

                motor::release( motor::move( mod_reg ) );
            }
            rs->add_child( motor::move( imported_node ) );
            root.add_child( motor::move( rs ) );
        }

        motor::release( motor::move( _root ) );
        _root = motor::shared( std::move( root ) );
#endif
        {
            auto const loc2 = motor::io::location_t( "01_scene_planet.teapot.gltf" );
            this_t::init_object_from_file( "teapot", loc2, mmgr );
        }
    }

    //**************************************************************************************
    void_t init_components( motor::string_in_t prefix, motor::gfx::msl_manager_mtr_t mmgr ) noexcept
    {
        // reload cameras
        {
            this_t::release_cameras();

            motor::scene::camera_collector_visitor_t v(
                [ & ]( motor::string_t node_name, motor::gfx::generic_camera_mtr_t borrowed )
            {
                _cameras.emplace_back( std::make_pair( node_name, motor::share( borrowed ) ) );
                return false; // do not collect
            } );
            motor::scene::node_t::traverser( _root ).apply( &v );

            if( !_cameras.empty() )
                _cam_id = 0;
            else
                motor::log::global_t::error( "scene has no cameras." );
        }

        motor::release( motor::move( _selected_node ) );
    }

    //**************************************************************************************
    void_t create_shadow_camera_and_framebuffer( motor::string_in_t prefix ) noexcept
    {
        // create sun camera and create shadow framebuffer
        {
            motor::gfx::generic_camera_t gcam;
            _sun_cam = motor::shared( std::move( gcam ) );

            _cameras.emplace_back( std::make_pair( "sun cam", motor::share( _sun_cam ) ) );

            float_t const w = _sun_cam->get_dims().x();
            float_t const h = _sun_cam->get_dims().y();

            auto fb = motor::graphics::framebuffer_object_t( prefix + ".shadow_depth_framebuffer" );
            fb.set_target( motor::graphics::color_target_type::rgba_uint_8, 1 )
                .set_target( motor::graphics::depth_stencil_target_type::depth32 )
                .resize( size_t( 1920 >> 1 ), size_t( 1080 >> 1 ) );

            motor::release( motor::move( _shadow_depth_fb ) );
            _shadow_depth_fb = motor::shared( std::move( fb ) );
        }

        {
            auto fb = motor::graphics::framebuffer_object_t( prefix + ".shadow_accum_framebuffer" );
            fb.set_target( motor::graphics::color_target_type::rgba_uint_8, 1 )
                .set_target( motor::graphics::depth_stencil_target_type::depth32 )
                .resize( size_t( 1000 ), size_t( 1000 ) );

            motor::release( motor::move( _shadow_accum_fb ) );
            _shadow_accum_fb = motor::shared( std::move( fb ) );
        }
    }

    //**************************************************************************************
    void_t attach_msl_to_satellites(
        motor::demo::msl_id const msl_id, motor::graphics::msl_object_mtr_safe_t msl ) noexcept
    {
        for( auto & s : _satellites )
        {
            motor::scene::add_msl_to_set_visitor_t v(
                motor::demo::to_id( msl_id ), motor::move( msl ) );
            motor::scene::node_t::traverser( s.root ).apply( &v );
        }
    }

    //**************************************************************************************
    void_t init_msl_manager(
        motor::string_in_t prefix, motor::gfx::msl_manager_mtr_t mmgr ) noexcept
    {
        // manager
        {
            _own_mmgr->add( prefix + ".color_pass",
                motor::io::location_t( "01_scene_planet.shaders.color_pass.msl" ) );

            _reg0 = mmgr->unregister_funk( _reg0 );
            _reg0 = mmgr->register_funk(
                [ this ]( motor::string_in_t name, motor::graphics::msl_object_mtr_t msl )
            {
                if( name == "light_pass" )
                {
                    motor::scene::add_msl_to_set_visitor_t v(
                        motor::demo::to_id( motor::demo::msl_id::light_pass_id ),
                        motor::share( msl ) );
                    motor::scene::node_t::traverser( _root ).apply( &v );

                    this_t::attach_msl_to_satellites(
                        motor::demo::msl_id::light_pass_id, motor::share( msl ) );
                }
                else if( name == "shadow_light_pass" )
                {
                    {
                        motor::scene::add_msl_to_set_visitor_t v(
                            motor::demo::to_id( motor::demo::msl_id::shadow_light_pass_id ),
                            motor::share( msl ) );
                        motor::scene::node_t::traverser( _root ).apply( &v );
                    }

                    {
                        this_t::attach_msl_to_satellites(
                            motor::demo::msl_id::shadow_light_pass_id, motor::share( msl ) );
                    }

                    {
                        motor::scene::connect_msl_slot_visitor_t v(
                            motor::demo::to_id( motor::demo::msl_id::shadow_light_pass_id ),
                            [ & ]( motor::wire::inputs_ref_t inputs )
                        {
#if 1
                            {
                                auto * input = inputs.borrow_or_add(
                                    "bias", motor::shared( motor::wire::is_float_t( 0.02f ) ) );
                                if( input ) input->connect( motor::share( _bias ) );
                            }
                            {
                                auto * input = inputs.borrow_or_add( "light_intensity",
                                    motor::shared( motor::wire::is_float_t( 0.0f ) ) );
                                if( input ) input->connect( motor::share( _light_intensity ) );
                            }

#else
                            {
                                auto * input = inputs.borrow_or_add(
                                    "shininess", motor::shared( this_t::float_is_t( 0.0f ) ) );
                                if( input ) input->connect( motor::share( _shininess ) );
                            }

                            {
                                auto * input = inputs.borrow_or_add( "specular_strength",
                                    motor::shared( this_t::float_is_t( 0.0f ) ) );
                                if( input ) input->connect( motor::share( _specular_strength ) );
                            }

                            {
                                auto * input = inputs.borrow_or_add( "light_intensity",
                                    motor::shared( this_t::float_is_t( 0.0f ) ) );
                                if( input ) input->connect( motor::share( _light_intensity ) );
                            }

                            {
                                auto * input = inputs.borrow_or_add(
                                    "hemi_top_color", motor::shared( this_t::vec3_is_t() ) );
                                if( input ) input->connect( motor::share( _hemi_top_color ) );
                            }
#endif
                        } );
                        motor::scene::node_t::traverser( _root ).apply( &v );
                    }
                }
                else if( name == "shadow_depth_pass" )
                {
                    motor::scene::add_msl_to_set_visitor_t v(
                        motor::demo::to_id( motor::demo::msl_id::shadow_depth_id ),
                        motor::share( msl ) );
                    motor::scene::node_t::traverser( _root ).apply( &v );

                    {
                        this_t::attach_msl_to_satellites(
                            motor::demo::msl_id::shadow_depth_id, motor::share( msl ) );
                    }
                }
                else if( name == "depth_pass" )
                {
                    motor::scene::add_msl_to_set_visitor_t v(
                        motor::demo::to_id( motor::demo::msl_id::depth_pass_id ),
                        motor::share( msl ) );
                    motor::scene::node_t::traverser( _root ).apply( &v );

                    {
                        this_t::attach_msl_to_satellites(
                            motor::demo::msl_id::depth_pass_id, motor::share( msl ) );
                    }
                }
                else if( name == "normal_vis_pass" )
                {
                    motor::scene::add_msl_to_set_visitor_t v(
                        motor::demo::to_id( motor::demo::msl_id::normal_vis_pass_id ),
                        motor::share( msl ) );
                    motor::scene::node_t::traverser( _root ).apply( &v );

                    {
                        this_t::attach_msl_to_satellites(
                            motor::demo::msl_id::normal_vis_pass_id, motor::share( msl ) );
                    }
                }
            } );

            _reg1 = _own_mmgr->unregister_funk( _reg1 );
            _reg1 = _own_mmgr->register_funk(
                [ this, prefix ]( motor::string_in_t name, motor::graphics::msl_object_mtr_t msl )
            {
                if( name == prefix + ".color_pass" )
                {
                    motor::scene::add_msl_to_set_visitor_t v(
                        motor::demo::to_id( motor::demo::msl_id::color_pass_id ),
                        motor::share( msl ) );
                    motor::scene::node_t::traverser( _root ).apply( &v );
                }
            } );
        }
    }

    //**************************************************************************************
    void_t init_and_connect_nodes( motor::string_in_t prefix ) noexcept
    {
        // reconnect nodes
        {
            this_t::release_node_dump();

            auto t = motor::shared( motor::wire::funk_node_t( "update sync",
                [ = ]( motor::wire::funk_node_ptr_t ) { this->_update_sync = 2; } ) );

            _node_dump.emplace_back( motor::share( t ) );
            _merger->then( motor::move( t ) );
        }

        // make node connections
        {
            auto tgn =
                motor::shared( motor::wire::trigger_filter_node_t( "base time trigger node" ) );

            // [0;1]
            {
                auto const f0 = tgn->add_filter(
                    [ & ]( motor::wire::trigger_filter_node_t::filter_data const & d )
                { return std::fmod( d.time, 1.0f ); }, { .duration = -1.0f } );

                tgn->connect_time_is( motor::share( _time ) );
                tgn->connect_signal_is( f0, motor::share( _time ) );
                _fid_zero_one = f0;
            }

            //
            {
                auto iter = std::find_if( _animations.begin(), _animations.end(),
                    [ & ]( auto const & item ) { return item.name == "ring.animation.base"; } );

                if( iter != _animations.end() )
                {
                    auto const [ begin_ms, end_ms ] = iter->node->get_time_range_as_pair();

                    if( end_ms > begin_ms )
                    {
                        double_t const begin_s = double_t( begin_ms ) / 1000.0;
                        double_t const length_s = double_t( end_ms - begin_ms ) / 1000.0;

                        auto const id =
                            tgn->add_filter( [ begin_s, length_s ]( auto const & d ) -> float {
                            return float( begin_s + std::fmod( double_t( d.time_rel ), length_s ) );
                        }, { .duration = -1.0f } );

                        iter->node->connect_time_is( tgn->get_signal_os( id ).second );

                        tgn->connect_time_is( motor::share( _time ) );
                        tgn->connect_signal_is( id, motor::share( _time ) );

                        _f1_pingpong = id;
                    }
                }
            }

            {
                auto iter = std::find_if( _animations.begin(), _animations.end(),
                    [ & ]( auto const & item ) { return item.name == "sphere.rotate"; } );

                if( iter != _animations.end() )
                {
                    auto const [ begin_ms, end_ms ] = iter->node->get_time_range_as_pair();

                    if( end_ms > begin_ms )
                    {
                        double_t const begin_s = double_t( begin_ms ) / 1000.0;
                        double_t const length_s = double_t( end_ms - begin_ms ) / 1000.0;

                        auto const id =
                            tgn->add_filter( [ begin_s, length_s ]( auto const & d ) -> float {
                            return float( begin_s + std::fmod( double_t( d.time_rel ), length_s ) );
                        }, { .duration = -1.0f } );

                        iter->node->connect_time_is( tgn->get_signal_os( id ).second );

                        tgn->connect_time_is( motor::share( _time ) );
                        tgn->connect_signal_is( id, motor::share( _time ) );

                        // save the id?
                        //_f1_pingpong = id;
                    }
                }
            }

            _time_trigger = motor::move( tgn );
            _start_node->then( motor::share( _time_trigger ) );
        }

        // make node connections
        {
            auto tfn = motor::shared( motor::wire::trigger_filter_node_t( "2nd time trigger" ) );

            {
                auto iter = std::find_if( _animations.begin(), _animations.end(),
                    [ & ]( auto const & item ) { return item.name == "outer.ring.kick"; } );

                if( iter != _animations.end() )
                {
                    auto const [ begin_ms, end_ms ] = iter->node->get_time_range_as_pair();

                    if( end_ms > begin_ms )
                    {
                        // time
                        {
                            double_t const begin_s = double_t( begin_ms ) / 1000.0;
                            double_t const length_s = double_t( end_ms - begin_ms ) / 1000.0;

                            auto const id =
                                tfn->add_filter( [ begin_s, length_s ]( auto const & d ) -> float {
                                return float(
                                    begin_s + std::fmod( double_t( d.time_rel ), length_s ) );
                            }, { .duration = -1.0f } );
                            iter->node->connect_time_is( tfn->get_signal_os( id ).second );
                            tfn->connect_signal_is( id, motor::share( _time ) );
                            _kid_short_kick = id;
                        }

                        // weight
                        {
                            auto const id = tfn->add_filter( []( auto const & d ) -> float
                            {
                                auto const zo = d.time_rel / d.duration;

                                // return motor::math::fn< float_t >::pulse( zo, 0.2f, 0.8f );
                                return std::sin( zo * float_t( std::numbers::pi ) );
                            }, { .duration = 0.5f } );
                            iter->node->borrow_weight_is()->set_value( 0.0f );
                            iter->node->borrow_weight_is()->connect(
                                tfn->get_signal_os( id ).second );
                        }

                        tfn->connect_time_is( motor::share( _time ) );
                    }
                }
            }

            _kick_trigger = motor::move( tfn );
            _start_node->then( motor::share( _kick_trigger ) )
                ->then( motor::share( _gltf_time_node ) );
        }

        // attach controllers
        {
            _time_trigger->then( motor::share( _gltf_time_node ) );
        }

        {
            _gvw.build( _gv, _start_node );
        }
    }

    //************************************************************************************
    void_t update_and_test_satellite_attachment(
        motor::demo::iscene::update_data_cref_t ud ) noexcept
    {
        size_t num_attached = 0;

        // #1 : update all state machines
        for( auto & o : _orbits )
        {
            if( num_attached == 3 ) break;

            o.tsm.update( ud.relative,
                [ &o, &ud, &num_attached, this ](
                    orbit_path::state_machine_t::state_funk_params const & params )
            {
                if( params.call_type == orbit_path::state_machine_t::call_state::abort )
                    return orbit_path::orbit_object_state_result::failed;

                if( params.cur_state == this_t::orbit_path_t::orbit_object_state::hidden &&
                    params.call_type == orbit_path::state_machine_t::call_state::enter )
                {
                    if( !o.has_satellite() ) return orbit_path::orbit_object_state_result::ok;

                    {
                        auto & s = _satellites[ o.satellite_id ];

                        _time_trigger->disconnect( s.gltf_node );

                        auto const res = s.parent->detach( s.root );
                        assert( res == motor::scene::result::ok );

                        motor::release( motor::share_unsafe( s.root ) );
                        s.parent = nullptr;

                        o.satellite_id = size_t( -1 );
                        o.time_point_ms = ud.absolute;
                        --num_attached;
                    }

                    return orbit_path::orbit_object_state_result::ok;
                }
                else if( params.cur_state == this_t::orbit_path_t::orbit_object_state::appearing &&
                         params.call_type == orbit_path::state_machine_t::call_state::enter )
                {
                    // search for next free satellite which can be attached
                    // to the orbit.
                    size_t s_id = size_t( -1 );
                    {
                        while(
                            ++s_id < _satellites.size() && _satellites[ s_id ].parent != nullptr )
                            ;
                        if( s_id == _satellites.size() )
                            return orbit_path::orbit_object_state_result::ok;
                    }

                    // search orbit node in scene graph
                    {
                        motor::scene::for_each_node_visitor v(
                            [ this, s_id, &o ](
                                motor::scene::for_each_node_visitor::for_each_data const & d )
                        {
                            if( d.name == o.name )
                            {
                                if( auto * n =
                                        dynamic_cast< motor::scene::logic_group * >( d.node ) )
                                {
                                    n->add_child( motor::share( _satellites[ s_id ].root ) );
                                    _satellites[ s_id ].parent = n;
                                }

                                return motor::scene::result::break_traversal;
                            }
                            return motor::scene::result::ok;
                        } );
                        motor::scene::node_t::traverser( _root ).apply( &v );
                    }
                    o.satellite_id = s_id;
                    o.time_point_ms = ud.absolute;

                    for( auto & a : _satellites[ s_id ].animations )
                    {
                        a.weight->set_and_exchange( 0.0f );

                        if( a.name == "satellite.appear" )
                        {
                            a.weight->set_and_exchange( 1.0f );
                            // a.weight->connect_to_inputs(
                            //   _time_trigger->get_signal_os( _fid_zero_one ).second );
                            a.node->connect_time_is(
                                _time_trigger->get_signal_os( _fid_zero_one ).second );
                            a.node->set_input_mode_sec_is(
                                motor::scene::animation_clip_node::input_mode::normalized );
                        }
                    }
                    {

                        _satellites[ s_id ].gltf_node->borrow_time_is()->connect(
                            motor::share( _time ) );
                    }
                    {
                        _time_trigger->then( motor::share( _satellites[ s_id ].gltf_node ) );
                        _satellites[ s_id ].merger_node->then( motor::share( _end_node ) );
                    }
                }
                else if( params.cur_state == this_t::orbit_path_t::orbit_object_state::visible &&
                         params.call_type == orbit_path::state_machine_t::call_state::enter )
                {
                    for( auto & a : _satellites[ o.satellite_id ].animations )
                    {
                        a.weight->set_and_exchange( 0.0f );

                        if( a.name == "satellite.rotate" )
                        {
                            a.weight->set_and_exchange( 1.0f );
                            a.node->connect_time_is(
                                _time_trigger->get_signal_os( _fid_zero_one ).second );
                            a.node->set_input_mode_sec_is(
                                motor::scene::animation_clip_node::input_mode::normalized );
                        }
                    }
                }
                else if( params.cur_state ==
                             this_t::orbit_path_t::orbit_object_state::disappearing &&
                         params.call_type == orbit_path::state_machine_t::call_state::enter )
                {
                    for( auto & a : _satellites[ o.satellite_id ].animations )
                    {
                        a.weight->set_and_exchange( 0.0f );

                        if( a.name == "satellite.disappear" )
                        {
                            a.weight->set_and_exchange( 1.0f );
                            // a.weight->connect_to_inputs(
                            //   _time_trigger->get_signal_os( _fid_zero_one ).second );
                            a.node->connect_time_is(
                                _time_trigger->get_signal_os( _fid_zero_one ).second );
                            a.node->set_input_mode_sec_is(
                                motor::scene::animation_clip_node::input_mode::normalized );
                        }
                    }
                }
                return orbit_path::orbit_object_state_result::ok;
            } );
        }
    }

    //************************************************************************************
    virtual void_t on_release( motor::demo::iscene::on_release_data_in_t ord ) noexcept
    {

        _reg0 = ord.mmgr->unregister_funk( _reg0 );
        _reg1 = _own_mmgr->unregister_funk( _reg1 );

        this_t::release_all_objects();
    }

    //************************************************************************************
    // start parallel work
    void_t on_update_stage1( motor::demo::iscene::update_data_cref_t ud ) noexcept
    {

        _gltf_mon->for_each_and_swap(
            [ & ]( motor::io::location_cref_t loc, motor::io::monitor_t::notify const n )
        { this_t::reinit_everything( this_t::name(), loc, ud.mmgr ); } );

        if( _update_sync != 0 ) return;
        _update_sync = 1;

        {
            float_t t = ud.relative_seconds;
            // t = motor::math::fn< float_t >::mod( t, 9.0 );
            //  t = motor::math::fn<float_t>::abs( t ) ;
            //  t = 1.0f - t ;

            _time->set_and_exchange( t );
            _dt->set_and_exchange( ud.cont_dt_sec );
        }

        {
            motor::concurrent::global_t::schedule(
                _start_node->get_task(), motor::concurrent::schedule_type::pool );
        }
    }

    //************************************************************************************
    // do work after parallel work is done.
    void_t on_update_stage2( motor::demo::iscene::update_data_cref_t ud ) noexcept
    {
        if( _update_sync != 2 ) return;
        _update_sync = 0;

        _time_trigger->trigger();

        if( ud.kicks->onset_value() > 0.5f ) _kick_trigger->trigger();
    }

    //************************************************************************************
    virtual void_t on_update( motor::demo::iscene::update_data_cref_t ud ) noexcept
    {
        _own_mmgr->on_update();

        this_t::update_and_test_satellite_attachment( ud );

        this_t::on_update_stage1( ud );
        this_t::on_update_stage2( ud );
    }

    //************************************************************************************
    virtual void_t on_resize(
        motor::demo::window_type const wt, uint_t const width, uint_t const height ) noexcept
    {
    }

    //************************************************************************************
    virtual void_t on_graphics( motor::demo::iscene::on_graphics_data_in_t gd ) noexcept
    {

        // sun cam creation
        // here we need the world box which is used to create the othographic box
        // so that the camera can see all the geometry/objects in the scene
        // 1. create loot_at using the light direction
        // 2. transform the world aabb into view space world aabb-> view obb-> view aabb
        // 3. use view aabb for width, height, near, far computation
        // 4. create orthographic projection
        // 5. fix cam position in view space using the view aabb
        // 6. transform new cam position back to world space and assign to camera.
        {
            motor::gfx::directional_light_mtr_t lg = nullptr;

            // find sun light direction
            // in this case, just take the first directional we find and
            // use that as the sun light.
            {
                motor::scene::light_collector_visitor_t vis;
                motor::scene::node_t::traverser( _root ).apply( &vis );
                vis.for_each_light( [ & ]( size_t const i, motor::gfx::light_mtr_t light )
                {
                    if( light->is_shadow_casting() &&
                        light->get_light_type() == motor::gfx::light_type::directional )
                    {
                        lg = static_cast< motor::gfx::directional_light_mtr_t >( light );
                        return false;
                    }
                    return true;
                } );
            }

            if( lg != nullptr )
            {
                // create look at
                auto const dir = lg->get_transformed_direction().normalized();
                _sun_cam->look_at_by_dir( motor::math::vec3f_t(), dir.negated() );

                // transform world aabb to view space => view obb
                auto const view_obb = motor::collide::transform3f_t::from_aabb(
                    _world_bounds, motor::math::m3d::trafof_t( _sun_cam->get_view_matrix() ) );

                // transform view obb to aabb in view space => view aabb
                auto const view_aabb = motor::collide::transform_bounds3f_t::to_aabb( view_obb );

                // now because the box is camera aligned, we can easily grap the values.
                float_t const margin = 0.5f;
                float_t const near_plane = 0.1f;
                float_t const far_plane =
                    near_plane + view_aabb.get_max().z() - view_aabb.get_min().z() + 2.0f * margin;

                // fix projection
                {
                    float_t const width = view_aabb.get_dims().x() + 2.0f * margin;
                    float_t const height = view_aabb.get_dims().y() + 2.0f * margin;

                    _sun_cam->set_dims( width, height, near_plane, far_plane );
                    _sun_cam->orthographic();
                }

                // fix position
                {
                    auto const center = view_aabb.get_center();
                    auto const position_view = motor::math::vec3f_t(
                        center.x(), center.y(), view_aabb.get_max().z() + near_plane + margin );

                    auto const position_world = ( _sun_cam->get_camera_matrix() *
                                                  motor::math::vec4f_t( position_view, 1.0f ) )
                                                    .xyz();

                    _sun_cam->translate_to( position_world );
                }

                // at this point, the sun cam should enclose the whole scene.
            }
        }

        {
            if( _draw_debug )
            {
                motor::scene::debug_graphics_visitor_t::draw_context dc = {
                    _cameras[ _cam_id ].second, _pr, 0, true };

                motor::scene::debug_graphics_visitor_t v( dc );
                motor::scene::node_t::traverser( _root ).apply( &v );

                //_max_depth = v.get_max_depth();
            }

            // render sun_cam frustum
            if( _draw_debug )
            {
                std::array< motor::math::vec3f_t, 8 > points;
                if( _sun_cam->get_frustum().points( points ) )
                {
                    _pr->draw_wire_cube( points, motor::math::vec4f_t( 0.0f, 1.0f, 0.0f, 1.0f ) );
                }
            }
        }

        _pr->set_view_proj( _cameras[ _cam_id ].second->get_view_matrix(),
            _cameras[ _cam_id ].second->get_proj_matrix() );

        _pr->prepare_for_rendering();

        {
            motor::scene::trafo_visitor_t v;
            motor::scene::node_t::traverser( _root ).apply( &v );
            _world_bounds = v.get_world_box();
        }

        {
            motor::scene::variable_update_visitor_t v;
            motor::scene::node_t::traverser( _root ).apply( &v );
        }
    }

    //************************************************************************************
    virtual void_t on_render_init( motor::demo::iscene::on_render_data_in_t rd,
        motor::graphics::gen4::frontend::fence_funk_t funk ) noexcept
    {

        if( rd.wt == motor::demo::window_type::debug )
        {
            rd.fe->configure< motor::graphics::state_object_t >( _root_so );
            _pr->configure( rd.fe );
        }

        if( rd.wt == motor::demo::window_type::production )
        {
            rd.fe->configure< motor::graphics::state_object_t >( _final_so );
            rd.fe->configure< motor::graphics::state_object_t >( _light_so );

            rd.fe->configure< motor::graphics::state_object_t >( _shadow_depth_so );
            rd.fe->configure< motor::graphics::framebuffer_object_t >( _shadow_depth_fb );
            rd.fe->configure< motor::graphics::state_object_t >( _shadow_accum_so );
            rd.fe->configure< motor::graphics::framebuffer_object_t >( _shadow_accum_fb );
        }
        rd.fe->fence( funk );

        // send all msl objects to be configured for this window.
        _own_mmgr->on_render_init( rd.fe );
    }

    //************************************************************************************
    virtual void_t on_render_deinit( motor::demo::iscene::on_render_data_in_t rd,
        motor::graphics::gen4::frontend::fence_funk_t funk ) noexcept
    {
        _own_mmgr->on_render_release( rd.fe );

        if( rd.wt == motor::demo::window_type::debug )
        {
            rd.fe->release< motor::graphics::state_object_t >( _root_so );
            _pr->release( rd.fe );
        }

        if( rd.wt == motor::demo::window_type::production )
        {
            rd.fe->release< motor::graphics::state_object_t >( _light_so );
            rd.fe->release< motor::graphics::state_object_t >( _root_so );
            rd.fe->release< motor::graphics::state_object_t >( _final_so );
            rd.fe->release< motor::graphics::state_object_t >( _shadow_depth_so );
            rd.fe->release< motor::graphics::framebuffer_object_t >( _shadow_depth_fb );
            rd.fe->release< motor::graphics::state_object_t >( _shadow_accum_so );
            rd.fe->release< motor::graphics::framebuffer_object_t >( _shadow_accum_fb );
        }

        rd.fe->fence( funk );
    }

    //************************************************************************************
    virtual void_t on_frame_done( motor::demo::iscene::on_frame_done_data_in_t ) noexcept
    {
        _own_mmgr->on_frame_done();
    }

    //************************************************************************************
    virtual void_t on_render_debug( motor::demo::iscene::on_render_data_in_t rd ) noexcept
    {
        _own_mmgr->on_render( rd.fe );

        if( _cam_id != size_t( -1 ) )
        {
            rd.fe->push( _root_so );
            motor::gfx::generic_camera_mtr_t cam = _cameras[ _cam_id ].second;
            if( _render_normals )
            {
                motor::scene::render_visitor_t vis(
                    motor::demo::to_id( motor::demo::msl_id::normal_vis_pass_id ), rd.fe, cam );
                motor::scene::node_t::traverser( _root ).apply( &vis );
            }
            else
            {

                // cam->set_dims( 1000.0f, 1000.0f, 1.0f, 1000.0f) ;
                motor::scene::render_visitor_t vis(
                    motor::demo::to_id( motor::demo::msl_id::default_id ), rd.fe, cam );
                motor::scene::node_t::traverser( _root ).apply( &vis );
            }
            rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
        }

        _pr->prepare_for_rendering( rd.fe );
        _pr->render( rd.fe );
    }

    //************************************************************************************
    virtual void_t on_render_final_offscreen( motor::demo::iscene::on_render_data_in_t rd ) noexcept
    {
        // make shadow pass for sun light
        if( _sun_cam )
        {
            rd.fe->use( _shadow_depth_fb );
            rd.fe->push( _shadow_depth_so );
            motor::gfx::generic_camera_mtr_t cam = _sun_cam;
            motor::scene::render_visitor_t vis(
                motor::demo::to_id( motor::demo::msl_id::shadow_depth_id ), 0, rd.fe, cam );
            motor::scene::node_t::traverser( _root ).apply( &vis );
            rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
            rd.fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
        }

// render light source shadow into shadow accum buffer
#if 0
        {
            rd.fe->use( _shadow_accum_fb );
            rd.fe->push( _shadow_accum_so );
            motor::gfx::generic_camera_mtr_t cam = _cameras[ _cam_id ].second;
            motor::scene::render_visitor_t vis(
                motor::demo::to_id( motor::demo::msl_id::shadow_accum_id ), rd.fe, cam );
            motor::scene::node_t::traverser( _root ).apply( &vis );
            rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
            rd.fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
        }
#endif
    }

    //************************************************************************************
    virtual void_t on_render_final_depth_pass(
        motor::demo::iscene::on_render_data_in_t rd ) noexcept
    {
        if( _cam_id != size_t( -1 ) )
        {
            rd.fe->push( _final_so );
            {
                motor::gfx::generic_camera_mtr_t cam = _cameras[ _cam_id ].second;
                motor::scene::render_visitor_t vis(
                    motor::demo::to_id( motor::demo::msl_id::depth_pass_id ), rd.fe, cam );

                motor::scene::node_t::traverser( _root ).apply( &vis );
            }

            rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
        }
    }

    //************************************************************************************
    virtual void_t on_render_final( motor::demo::iscene::on_render_data_in_t rd ) noexcept
    {
        _own_mmgr->on_render( rd.fe );

        if( _cam_id != size_t( -1 ) )
        {
            rd.fe->push( _final_so );

#if 1
            size_t render_id = size_t( 0 );

            if( _cam_id != size_t( -1 ) )
            {
                rd.fe->push( _final_so );

#if 0
                {
                    motor::scene::render_visitor_t rnd_vis(
                    motor::demo::to_id( motor::demo::msl_id::default_id ), ++render_id, rd.fe,
                    _cameras[ _cam_id ].second );
                motor::scene::node_t::traverser( _root ).apply( &rnd_vis );
                }
#endif
                {
#if 1
                    rd.fe->push( _light_so );
                    if( _sun_cam )
                    {

                        motor::gfx::directional_light_t dl( _sun_cam->get_direction().negated() );
                        motor::gfx::single_shadow_data_t sd = { _sun_cam->get_proj_matrix(),
                            _sun_cam->get_view_matrix(),
                            this_t::name() + ".shadow_depth_framebuffer.depth" };

                        motor::gfx::generic_camera_mtr_t cam = _cameras[ _cam_id ].second;

                        motor::scene::light_pass_render_visitor_t vis(
                            motor::demo::to_id( motor::demo::msl_id::shadow_light_pass_id ),
                            ++render_id, rd.fe, cam, &dl, &sd );

                        motor::scene::node_t::traverser( _root ).apply( &vis );
                    }
                    rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
#endif
                }

                rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
            }

#else // old
      // if previous render ids were used, set this
      // value appropriately.
            size_t render_id = size_t( 0 );

            // render sun first
            {
                motor::gfx::directional_light_t dl( _sun_cam->get_direction().negated() );
                motor::gfx::single_shadow_data_t sd = { _sun_cam->get_proj_matrix(),
                    _sun_cam->get_view_matrix(), "scene.01.shadow_depth_framebuffer.depth" };

                motor::gfx::generic_camera_mtr_t cam = _cameras[ _cam_id ].second;

                motor::scene::light_pass_render_visitor_t vis(
                    motor::demo::to_id( motor::demo::msl_id::shadow_light_pass_id ), ++render_id,
                    rd.fe, cam, &dl, &sd );

                motor::scene::node_t::traverser( _root ).apply( &vis );
            }

            rd.fe->push( light_so );

            // add all other lights
            {
                motor::scene::light_collector_visitor_t vis;
                motor::scene::node_t::traverser( _root ).apply( &vis );

                motor::gfx::generic_camera_mtr_t cam = _cameras[ _cam_id ].second;

                vis.for_each_light_component(
                    [ & ]( size_t const, motor::scene::light_component_mtr_t light )
                {
                    light->for_each_light( [ & ]( motor::gfx::light_mtr_t l )
                    {
                        motor::scene::light_pass_render_visitor_t vis_light(
                            motor::demo::to_id( motor::demo::msl_id::light_pass_id ), ++render_id,
                            rd.fe, cam, l );
                        motor::scene::node_t::traverser( _root ).apply( &vis_light );
                        return true;
                    } );
                } );
            }

            rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
#endif
            rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
        }
    }

    virtual void_t on_tool( motor::demo::iscene::on_tool_data_in_t ) noexcept
    {

        // SECTION: cameras
        {
            auto cams = _cc.borrow_cameras();
            cams.emplace_back( std::make_pair( "sun cam", _sun_cam ) );

            if( cams.size() > 0 )
            {
                size_t i = 0;
                static ImGuiComboFlags flags = 0;
                motor::vector< char const * > items( cams.size() );
                for( auto const & e : cams )
                {
                    items[ i++ ] = e.first.c_str();
                }

                motor::string_t combo_name = "Scene Camera##" + this_t::name();

                int item_selected_idx = _cam_id != size_t( -1 ) ? int_t( _cam_id ) : 0;
                const char * combo_preview_value = items[ item_selected_idx ];
                if( ImGui::BeginCombo( combo_name.c_str(), combo_preview_value, flags ) )
                {
                    for( int n = 0; n < items.size(); n++ )
                    {
                        const bool is_selected = ( item_selected_idx == n );
                        if( ImGui::Selectable( items[ n ], is_selected ) ) item_selected_idx = n;

                        // Set the initial focus when opening the combo (scrolling +
                        // keyboard navigation focus)
                        if( is_selected ) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();

                    _cam_id = size_t( item_selected_idx );
                }
            }
        }

        // render options
        {
            if( ImGui::Begin( "Render Options##scene.01" ) )
            {
                ImGui::Checkbox( "Render Normals#scene.01", &_render_normals );
                ImGui::Checkbox( "Draw Debug#scene.01", &_draw_debug );
            }
            ImGui::End();
        }

        // shadow
        {
            if( ImGui::Begin( "Shadow Options##scene.01" ) )
            {
                {
                    float_t v = _bias->get_value();
                    if( ImGui::SliderFloat( "shadow bias##scene.01", &v, 0.0001f, 0.1f ) )
                    {
                        _bias->set_and_exchange( v );
                    }
                }

                {
                    float_t v = _light_intensity->get_value();
                    if( ImGui::SliderFloat( "light intensity##scene.01", &v, 1.0f, 100.0f ) )
                    {
                        _light_intensity->set_and_exchange( v );
                    }
                }
            }
            ImGui::End();
        }

        {
            if( ImGui::Begin( "Playground ##scene.01" ) )
            {

                if( ImGui::Button( "Trigger" ) )
                {
                    for( auto & pc : _kick_controllers )
                    {
                        pc.kk->trigger();
                    }
                }
            }
            ImGui::End();
        }

        // #1 : nodes graph window
        if( ImGui::Begin( "node graph visualization" ) )
        {
            if( ImGui::Button( "Rebuild" ) )
            {
                _gvw.clear( _gv );
                _gvw.build( _gv, _start_node );
            }

            if( _can.begin( "canvas", {} ) )
            {
                _gv.begin( &_can );
                _gvw.visualize( _gv );
                _gv.end();
                _can.end();
            }
        }
        ImGui::End();

#if 0
        ImGui::Separator();

        // SECTION: Scene Graph
        {
            {
                motor::tool::imgui_node_visitor_t v( motor::move( _selected_node ) );
                motor::scene::node_t::traverser( _root ).apply( &v );
                _selected_node = v.move_selected();
            }
        }
#endif
    }

  private:

    void_t release_cameras( void_t ) noexcept
    {
        _cc.release();
        for( auto & cam : _cameras )
        {
            motor::release( motor::move( cam.second ) );
        }
        _cameras.clear();

        for( auto & csi : _cs )
            motor::release( motor::move( csi.cam ) );
        _cs.clear();
    }

    void_t release_node_dump( void_t ) noexcept
    {
        for( auto * ptr : _node_dump )
        {
            ptr->disconnect();
            motor::release( motor::move( ptr ) );
        }
        _node_dump.clear();

        motor::wire::release( motor::move( _time_trigger ) );
        motor::wire::release( motor::move( _kick_trigger ) );
        motor::wire::inode::disconnect_checked( _start_node );
        motor::wire::inode::disconnect_checked( _end_node );
    }

    void_t release_all_objects( void_t ) noexcept
    {
        motor::release( motor::move( _gltf_mon ) );

        motor::wire::release( motor::move( _time ) );
        motor::wire::release( motor::move( _dt ) );
        motor::wire::release( motor::move( _scale_os ) );
        motor::wire::release( motor::move( _gltf_time_node ) );
        motor::wire::release( motor::move( _merger ) );

        for( auto * n : _node_dump )
        {
            motor::release( motor::move( n ) );
        }
        _node_dump.clear();

        for( auto & n : _kick_controllers )
        {
            motor::release( motor::move( n.kk ) );
        }
        _kick_controllers.clear();

        motor::release( motor::move( _root_so ) );
        motor::release( motor::move( _final_so ) );
        motor::release( motor::move( _light_so ) );

        motor::release( motor::move( _root ) );
        motor::release( motor::move( _selected ) );

        this_t::release_cameras();
        motor::release( motor::move( _selected_node ) );

        this_t::release_node_dump();

        motor::release( motor::move( _sun_cam ) );

        motor::release( motor::move( _shadow_accum_so ) );
        motor::release( motor::move( _shadow_depth_so ) );
        motor::release( motor::move( _shadow_depth_fb ) );
        motor::release( motor::move( _shadow_accum_fb ) );

        motor::release( motor::move( _own_mmgr ) );

        motor::release( motor::move( _pr ) );

        for( auto & a : _animations )
        {
            motor::wire::release( motor::move( a.node ) );
            motor::release( motor::move( a.weight ) );
        }
        _animations.clear();

        for( auto & s : _satellites )
        {
            motor::wire::release( motor::move( s.gltf_node ) );
            motor::wire::release( motor::move( s.merger_node ) );
            motor::release( motor::move( s.root ) );

            for( auto & a : s.animations )
            {
                motor::release( motor::move( a.weight ) );
                motor::wire::release( motor::move( a.node ) );
            }
        }
        _satellites.clear();
    }

    void_t init_render_states( void_t ) noexcept
    {
        {
            motor::graphics::state_object_t so =
                motor::graphics::state_object_t( "scene.01.final_render_states" );

            {
                motor::graphics::render_state_sets_t rss;
#if 0
                rss.depth_s.do_change = true;
                rss.depth_s.ss.do_activate = true;
                rss.depth_s.ss.do_depth_write = true;
#endif
                rss.polygon_s.do_change = true;
                rss.polygon_s.ss.do_activate = true;
                rss.polygon_s.ss.fm = motor::graphics::fill_mode::fill;
                rss.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise;
                rss.polygon_s.ss.cm = motor::graphics::cull_mode::back;
#if 0
                rss.clear_s.do_change = true;
                rss.clear_s.ss.clear_color = motor::math::vec4f_t( 1.0f, 0.0f, 0.0f, 1.0f );
                rss.clear_s.ss.do_activate = true;
                rss.clear_s.ss.do_color_clear = true;
                rss.clear_s.ss.do_depth_clear = true;
#endif
#if 0
                rss.view_s.do_change = true;
                rss.view_s.ss.do_activate = false;
                rss.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, 500, 500 );
#endif
#if 0
                rss.blend_s.do_change = false ;
                rss.blend_s.ss.do_activate = true ;
                rss.blend_s.ss.blend_func = motor::graphics::blend_function::add ;
                rss.blend_s.ss.src_blend_factor = motor::graphics::blend_factor::one ;
                rss.blend_s.ss.dst_blend_factor = motor::graphics::blend_factor::one ;
#endif

                so.add_render_state_set( rss );
            }

            _final_so = motor::shared( motor::graphics::state_object_t( std::move( so ) ) );
        }

        {
            motor::graphics::state_object_t so =
                motor::graphics::state_object_t( "scene.01.root_render_states" );

            {
                motor::graphics::render_state_sets_t rss;
                rss.depth_s.do_change = true;
                rss.depth_s.ss.do_activate = true;
                rss.depth_s.ss.do_depth_write = true;
                rss.polygon_s.do_change = true;
                rss.polygon_s.ss.do_activate = true;
                rss.polygon_s.ss.fm = motor::graphics::fill_mode::fill;
                rss.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise;
                rss.polygon_s.ss.cm = motor::graphics::cull_mode::back;
                rss.clear_s.do_change = true;
                rss.clear_s.ss.clear_color = motor::math::vec4f_t( 0.5f, 0.5f, 0.5f, 1.0f );
                rss.clear_s.ss.do_activate = true;
                rss.clear_s.ss.do_color_clear = true;
                rss.clear_s.ss.do_depth_clear = true;
                rss.view_s.do_change = true;
                rss.view_s.ss.do_activate = false;
                rss.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, 500, 500 );
                so.add_render_state_set( rss );
            }

            _root_so = motor::shared( motor::graphics::state_object_t( std::move( so ) ) );
        }

        // light render states
        {
            motor::graphics::state_object_t so =
                motor::graphics::state_object_t( "scene.01.light_render_states" );

            {
                motor::graphics::render_state_sets_t rss;
                rss.depth_s.do_change = true;
                rss.depth_s.ss.do_activate = true;
                rss.depth_s.ss.do_depth_write = false;
                rss.depth_s.ss.compare_funk = motor::graphics::depth_compare::less_equal;

                rss.blend_s.do_change = true;
                rss.blend_s.ss.do_activate = true;
                rss.blend_s.ss.blend_func = motor::graphics::blend_function::add;
                rss.blend_s.ss.dst_blend_factor = motor::graphics::blend_factor::one;
                rss.blend_s.ss.src_blend_factor = motor::graphics::blend_factor::src_alpha;

#if 0
                // this is done in the frame restart of the
                // rendering backends. Here we can not do it
                // because we are using mutiple lights and therefore
                // render the scene scene multiple times.
                rss.clear_s.do_change = true;
                rss.clear_s.ss.clear_color = motor::math::vec4f_t( 0.5f, 0.9f, 0.5f, 1.0f );
                rss.clear_s.ss.do_activate = true;
                rss.clear_s.ss.do_color_clear = true;
                rss.clear_s.ss.do_depth_clear = true;
#endif

#if 0
                // do not need to set the viewport here. It is
                // done through the backends.
                rss.view_s.do_change = true;
                rss.view_s.ss.do_activate = false;
                rss.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, 500, 500 );
#endif

                so.add_render_state_set( rss );
            }

            _light_so = motor::shared( motor::graphics::state_object_t( std::move( so ) ) );
        }

        {
            motor::graphics::state_object_t so =
                motor::graphics::state_object_t( "scene.01.shadow_render_states" );

            {
                motor::graphics::render_state_sets_t rss;
                rss.depth_s.do_change = true;
                rss.depth_s.ss.do_activate = true;
                rss.depth_s.ss.do_depth_write = true;
                rss.polygon_s.do_change = true;
                rss.polygon_s.ss.do_activate = true;
                rss.polygon_s.ss.fm = motor::graphics::fill_mode::fill;
                rss.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise;
                rss.polygon_s.ss.cm = motor::graphics::cull_mode::back;

                rss.depth_s.ss.compare_funk = motor::graphics::depth_compare::less;
                rss.clear_s.do_change = true;
                rss.clear_s.ss.clear_color = motor::math::vec4f_t( 0.0f, 0.0f, 0.0f, 1.0f );
                rss.clear_s.ss.do_activate = true;
                rss.clear_s.ss.do_color_clear = true;
                rss.clear_s.ss.do_depth_clear = true;
                rss.view_s.do_change = true;
                rss.view_s.ss.do_activate = true;
                rss.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, 1920 >> 1, 1080 >> 1 );
                so.add_render_state_set( rss );
            }

            _shadow_depth_so = motor::shared( motor::graphics::state_object_t( std::move( so ) ) );
        }

        {
            motor::graphics::state_object_t so =
                motor::graphics::state_object_t( "scene.01.shadow_accum_render_states" );

            {
                motor::graphics::render_state_sets_t rss;
                rss.depth_s.do_change = true;
                rss.depth_s.ss.do_activate = true;
                rss.depth_s.ss.do_depth_write = true;
                rss.polygon_s.do_change = true;
                rss.polygon_s.ss.do_activate = true;
                rss.polygon_s.ss.fm = motor::graphics::fill_mode::fill;
                rss.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise;
                rss.polygon_s.ss.cm = motor::graphics::cull_mode::back;
                rss.clear_s.do_change = true;
                rss.clear_s.ss.clear_color = motor::math::vec4f_t( 0.0f, 0.0f, 0.0f, 1.0f );
                rss.clear_s.ss.do_activate = true;
                rss.clear_s.ss.do_color_clear = true;
                rss.clear_s.ss.do_depth_clear = true;
                rss.view_s.do_change = true;
                rss.view_s.ss.do_activate = true;
                rss.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, 1000, 1000 );
                so.add_render_state_set( rss );
            }

            _shadow_accum_so = motor::shared( motor::graphics::state_object_t( std::move( so ) ) );
        }
    }
};
motor_typedef( scene_01_planet );
} // namespace demos
