#include "mesh.h"
#include <cstdlib>
#include <iostream>
#include <memory>

int main() {
    int failures = 0;
    auto check = [&](bool value, const char* message) {
        if (!value) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
    };
    auto mesh = std::make_shared<black::MeshData>();
    mesh->vertices.resize(3);
    mesh->indices = {0, 1, 2};
    std::weak_ptr<const black::MeshData> weak = mesh;
    {
        black::MeshInstance first{mesh};
        black::MeshInstance second{mesh};
        second.world.at(3, 0) = 5.0f;
        check(first.mesh == second.mesh, "instances share mesh");
        check(first.world.at(3, 0) == 0.0f && second.world.at(3, 0) == 5.0f, "independent transforms");
        mesh.reset();
        check(!weak.expired() && first.mesh->indices.size() == 3, "instance retains mesh");
    }
    check(weak.expired(), "mesh released after final owner");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
