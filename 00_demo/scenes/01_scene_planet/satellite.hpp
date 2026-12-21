#pragma once

#include <motor/math/vector/vector2.hpp>
#include <motor/format/future_items.hpp>
#include <motor/std/string>

namespace demos::planet
{
struct satellite
{
    motor_this_typedefs( satellite );

    motor::string_t prefix;
    motor::scene::node_mtr_t root = nullptr;

    motor::wire::time_node_mtr_t gltf_node = nullptr;
    motor::wire::inode_mtr_t merger_node = nullptr;
    motor::format::scene_item::animations_t animations;

    // TODO: Import, clip lookup and release of the satellite's resources.
};
motor_typedef( satellite );
} // namespace demos::planet
