#pragma once

#include <motor/math/vector/vector2.hpp>
#include <motor/format/future_items.hpp>
#include <motor/std/string>

namespace demos::planet
{
struct satellite
{
    motor_this_typedefs( satellite );


    motor::scene::logic_group_mtr_t parent = nullptr ;


    motor::string_t prefix;



    

    // the satellites' scene root
    motor::scene::node_mtr_t root = nullptr;

    motor::wire::time_node_mtr_t gltf_node = nullptr;
    motor::wire::inode_mtr_t merger_node = nullptr;
    motor::format::scene_item::animations_t animations;

    // one clip time per animation
    motor::vector< motor::wire::time_trafo_node_mtr_t > time_clips;

    
};
motor_typedef( satellite );
} // namespace demos::planet
