#pragma once

#include <motor/core/timed_state_machine.hpp>
#include <motor/scene/node/logic_group.h>
#include <motor/std/string>
#include <motor/wire/kit/time_trafo_node.hpp>

#include <cstddef>

namespace demos::planet
{

using namespace motor::core::types;

struct orbit
{
    motor_this_typedefs( orbit );

    enum class state
    {
        hidden,
        appearing,
        visible,
        disappearing,
        abort
    };

    enum class result
    {
        ok,
        stay,

        failed
    };

    using

        state_machine_t = motor::core::timed_state_machine< state, result >;

    motor::string_t name;

    // Borrowed from the main scene. 
    // here the satellite can be attached
    motor::scene::logic_group_mtr_t anchor = nullptr; 
    size_t satellite_id = std::size_t( -1 );

    state_machine_t tsm;
    motor::wire::time_trafo_node_mtr_t clip_time = nullptr;

    // TODO: Set up transitions, attach/detach the satellite and drive its clips.

    bool_t has_satellite( void_t ) const noexcept
    {
        return satellite_id != size_t( -1 );
    }

    void_t init_transitions( void_t ) noexcept
    {
        // add states
        tsm.add_state( state::hidden, state_machine_t::time_ms_t( 0 ) );
        tsm.add_state( state::appearing, state_machine_t::time_ms_t( 1000 ) );
        tsm.add_state( state::visible, state_machine_t::time_ms_t( 5000 ) );
        tsm.add_state( state::disappearing, state_machine_t::time_ms_t( 1000 ) );
        tsm.add_state( state::abort, state_machine_t::time_ms_t( 0 ) );

        // add transitions
        tsm.add_transition( state::hidden, state::appearing, result::ok );
        tsm.add_transition( state::appearing, state::visible, result::ok );
        tsm.add_transition( state::visible, state::disappearing, result::ok );
        tsm.add_transition( state::disappearing, state::hidden, result::ok );

        // self transition
        tsm.add_transition( state::hidden, state::hidden, result::stay );
        tsm.add_transition( state::appearing, state::appearing, result::stay );
        tsm.add_transition( state::visible, state::visible, result::stay );
        tsm.add_transition( state::disappearing, state::disappearing, result::stay );

        tsm.add_transition( state::hidden, state::abort, result::failed );
        tsm.add_transition( state::appearing, state::abort, result::failed );
        tsm.add_transition( state::visible, state::abort, result::failed );
        tsm.add_transition( state::disappearing, state::abort, result::failed );

        tsm.add_transition( state::abort, state::hidden, result::ok );
    }
};
motor_typedef( orbit );
} // namespace demos::planet
