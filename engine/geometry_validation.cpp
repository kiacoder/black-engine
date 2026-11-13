#include "geometry_validation.h"

#include <limits>

namespace black::geometry {
namespace {

bool ExceedsByteLimit(std::size_t count, std::size_t elementSize, std::size_t limit) noexcept {
    return elementSize != 0 && count > limit / elementSize;
}

} // namespace

ValidationResult ValidateMesh(const MeshInput& input) noexcept {
    if (input.vertexCount == 0) return {ValidationError::emptyVertices, 0};
    if (!input.hasVertexData) return {ValidationError::nullVertexData, 0};
    if (input.vertexStride == 0 || ExceedsByteLimit(input.vertexCount, input.vertexStride, input.maxVertexBufferBytes))
        return {ValidationError::vertexBufferTooLarge, 0};
    if (input.indices == nullptr) {
        if (input.indexCount != 0) return {ValidationError::emptyIndices, 0};
        if (input.vertexCount % 3 != 0) return {ValidationError::incompleteTriangleList, 0};
        return {};
    }
    if (input.indexCount == 0) return {ValidationError::emptyIndices, 0};
    if (input.indexCount % 3 != 0) return {ValidationError::incompleteTriangleList, 0};
    if (ExceedsByteLimit(input.indexCount, sizeof(std::uint32_t), input.maxIndexBufferBytes))
        return {ValidationError::indexBufferTooLarge, 0};
    for (std::size_t i = 0; i < input.indexCount; ++i)
        if (input.indices[i] >= input.vertexCount) return {ValidationError::indexOutOfRange, i};
    return {};
}

ValidationResult ValidateInstanceCount(std::size_t instanceCount) noexcept {
    if (instanceCount == 0) return {ValidationError::emptyInstances, 0};
    if (instanceCount > static_cast<std::size_t>(0xFFFFFFFFu))
        return {ValidationError::vertexBufferTooLarge, 0};
    return {};
}

ValidationResult ValidateBatch(const BatchInput& input, std::size_t vertexStride) noexcept {
    if (input.vertexCount == 0) return {ValidationError::emptyVertices, 0};
    if (!input.hasVertexData) return {ValidationError::nullVertexData, 0};
    if (vertexStride == 0 || ExceedsByteLimit(input.vertexCount, vertexStride, input.maxVertexBufferBytes))
        return {ValidationError::vertexBufferTooLarge, 0};

    if (input.indices == nullptr) {
        if (input.indexCount != 0) return {ValidationError::emptyIndices, 0};
        if (input.requireNonIndexedTriangleList && input.vertexCount % 3 != 0)
            return {ValidationError::incompleteTriangleList, 0};
        return {};
    }

    if (input.indexCount == 0) return {ValidationError::emptyIndices, 0};
    if (input.indexCount % 3 != 0) return {ValidationError::incompleteTriangleList, 0};
    if (ExceedsByteLimit(input.indexCount, sizeof(std::uint32_t), input.maxIndexBufferBytes))
        return {ValidationError::indexBufferTooLarge, 0};

    for (std::size_t i = 0; i < input.indexCount; ++i) {
        if (input.indices[i] >= input.vertexCount) return {ValidationError::indexOutOfRange, i};
    }
    return {};
}

const wchar_t* ErrorMessage(ValidationError error) noexcept {
    switch (error) {
    case ValidationError::none: return L"Geometry batch is valid";
    case ValidationError::emptyVertices: return L"Geometry batch has no vertices";
    case ValidationError::vertexBufferTooLarge: return L"Geometry vertex buffer exceeds the supported view size";
    case ValidationError::incompleteTriangleList: return L"Triangle-list geometry must contain complete triangles";
    case ValidationError::emptyIndices: return L"Indexed geometry requires a non-empty index list";
    case ValidationError::indexBufferTooLarge: return L"Geometry index buffer exceeds the supported view size";
    case ValidationError::nullVertexData: return L"Geometry vertex data pointer is null";
    case ValidationError::indexOutOfRange: return L"Geometry index references a vertex outside its batch";
    case ValidationError::emptyInstances: return L"A mesh draw requires at least one instance";
    }
    return L"Unknown geometry validation error";
}

} // namespace black::geometry
