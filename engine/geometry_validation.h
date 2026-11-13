#pragma once

#include <cstddef>
#include <cstdint>

namespace black::geometry {

enum class ValidationError {
    none,
    emptyVertices,
    vertexBufferTooLarge,
    incompleteTriangleList,
    emptyIndices,
    indexBufferTooLarge,
    nullVertexData,
    indexOutOfRange,
    emptyInstances,
};

struct BatchInput {
    std::size_t vertexCount = 0;
    const std::uint32_t* indices = nullptr;
    std::size_t indexCount = 0;
    std::size_t maxVertexBufferBytes = 0xFFFFFFFFu;
    std::size_t maxIndexBufferBytes = 0xFFFFFFFFu;
    bool hasVertexData = true;
    bool requireNonIndexedTriangleList = true;
};

struct MeshInput {
    std::size_t vertexCount = 0;
    std::size_t vertexStride = 0;
    const std::uint32_t* indices = nullptr;
    std::size_t indexCount = 0;
    std::size_t maxVertexBufferBytes = 0xFFFFFFFFu;
    std::size_t maxIndexBufferBytes = 0xFFFFFFFFu;
    bool hasVertexData = true;
};

struct ValidationResult {
    ValidationError error = ValidationError::none;
    std::size_t offendingIndex = 0;

    explicit operator bool() const noexcept { return error == ValidationError::none; }
};

// Validates complete indexed or non-indexed mesh data before any GPU allocation.
ValidationResult ValidateMesh(const MeshInput& input) noexcept;
// Validates the mesh and its instance count before drawing.
ValidationResult ValidateInstanceCount(std::size_t instanceCount) noexcept;

// Validates triangle-list geometry and D3D-style view-size limits without platform APIs.
ValidationResult ValidateBatch(const BatchInput& input, std::size_t vertexStride) noexcept;
const wchar_t* ErrorMessage(ValidationError error) noexcept;

} // namespace black::geometry
