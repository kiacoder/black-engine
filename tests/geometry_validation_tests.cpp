#include "geometry_validation.h"

#include <array>
#include <cstdlib>
#include <iostream>

namespace {
int failures = 0;

void Check(bool condition, const char* name) {
    if (!condition) {
        std::cerr << "FAIL: " << name << '\n';
        ++failures;
    }
}

void ExpectError(const black::geometry::BatchInput& input, std::size_t stride,
                 black::geometry::ValidationError expected, const char* name) {
    const auto result = black::geometry::ValidateBatch(input, stride);
    Check(result.error == expected, name);
}

} // namespace

int main() {
    using black::geometry::BatchInput;
    using black::geometry::ValidationError;
    constexpr std::size_t stride = 20;

    constexpr std::array<std::uint32_t, 6> quadIndices{0, 1, 2, 0, 2, 3};
    Check(static_cast<bool>(black::geometry::ValidateBatch({3, nullptr, 0}, stride)), "non-indexed triangle accepted");
    Check(static_cast<bool>(black::geometry::ValidateBatch({6, nullptr, 0}, stride)), "non-indexed quad accepted");
    Check(static_cast<bool>(black::geometry::ValidateBatch({4, quadIndices.data(), quadIndices.size()}, stride)),
          "indexed quad accepted");

    ExpectError({0, nullptr, 0}, stride, ValidationError::emptyVertices, "empty vertices rejected");
    ExpectError({3, nullptr, 0, 1000, 1000, false}, stride, ValidationError::nullVertexData, "null vertex data rejected");
    ExpectError({2, nullptr, 0}, stride, ValidationError::incompleteTriangleList, "incomplete non-indexed triangle rejected");
    ExpectError({3, nullptr, 1}, stride, ValidationError::emptyIndices, "indices without pointer rejected");
    ExpectError({4, quadIndices.data(), 0}, stride, ValidationError::emptyIndices, "empty indexed batch rejected");
    constexpr std::array<std::uint32_t, 4> incompleteIndices{0, 1, 2, 3};
    ExpectError({4, incompleteIndices.data(), incompleteIndices.size()}, stride,
                ValidationError::incompleteTriangleList, "incomplete indexed triangle rejected");
    constexpr std::array<std::uint32_t, 3> invalidIndices{0, 1, 4};
    const auto invalidIndex = black::geometry::ValidateBatch({4, invalidIndices.data(), invalidIndices.size()}, stride);
    Check(invalidIndex.error == ValidationError::indexOutOfRange && invalidIndex.offendingIndex == 2,
          "out-of-range index rejected and identified");
    ExpectError({4, quadIndices.data(), quadIndices.size(), 79, 1000}, stride,
                ValidationError::vertexBufferTooLarge, "vertex byte limit enforced");
    ExpectError({4, quadIndices.data(), quadIndices.size(), 1000, 20}, stride,
                ValidationError::indexBufferTooLarge, "index byte limit enforced");
    ExpectError({3, nullptr, 0}, stride, ValidationError::none, "explicit none expectation");

    constexpr std::array<std::uint32_t, 36> cubeIndices{
        0,1,2,0,2,3, 4,6,5,4,7,6, 0,4,5,0,5,1,
        3,2,6,3,6,7, 1,5,6,1,6,2, 0,3,7,0,7,4};
    const black::geometry::MeshInput cube{8, 24, cubeIndices.data(), cubeIndices.size()};
    Check(static_cast<bool>(black::geometry::ValidateMesh(cube)), "indexed cube mesh accepted");
    Check(static_cast<bool>(black::geometry::ValidateInstanceCount(2)), "multiple instances accepted");
    Check(black::geometry::ValidateInstanceCount(0).error == ValidationError::emptyInstances,
          "zero instances rejected");
    constexpr std::array<std::uint32_t, 3> invalidCubeIndices{0, 1, 8};
    const auto invalidMesh = black::geometry::ValidateMesh({8, 24, invalidCubeIndices.data(), invalidCubeIndices.size()});
    Check(invalidMesh.error == ValidationError::indexOutOfRange && invalidMesh.offendingIndex == 2,
          "whole mesh validates indices before use");
    Check(black::geometry::ValidateMesh({8, 24, cubeIndices.data(), cubeIndices.size(), 191, 1000}).error ==
              ValidationError::vertexBufferTooLarge,
          "whole mesh vertex buffer limit enforced");
    Check(black::geometry::ValidateMesh({8, 24, cubeIndices.data(), cubeIndices.size(), 1000, 143}).error ==
              ValidationError::indexBufferTooLarge,
          "whole mesh index buffer limit enforced");

    if (failures) {
        std::cerr << failures << " geometry validation check(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All geometry validation checks passed\n";
    return EXIT_SUCCESS;
}
