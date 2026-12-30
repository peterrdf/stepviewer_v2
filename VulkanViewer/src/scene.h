#pragma once

#include "_ap_mvc.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

struct Vertex
{
	float position[3];
	float normal[3];
};

enum class Primitive { Triangles, Edges, Lines, Points };

struct DrawItem
{
	Primitive primitive;
	uint32_t firstIndex;
	uint32_t indexCount;
	int32_t vertexOffset;
	_instance* instance;
	_model* model;
	uint32_t pickID; // index in Scene::instances + 1
	glm::mat4 transform;
	glm::vec4 diffuse;
	glm::vec3 ambient;
};

struct Box
{
	glm::vec3 min = glm::vec3(1e30f);
	glm::vec3 max = glm::vec3(-1e30f);

	bool valid() const { return min.x <= max.x; }
	void add(const glm::vec3& point) { min = glm::min(min, point); max = glm::max(max, point); }
};

// Geometry of the loaded models in the layout used by the renderer
struct Scene
{
	std::vector<Vertex> vertices;
	std::vector<uint32_t> indices;
	std::vector<DrawItem> items;
	std::vector<_instance*> instances;
	std::vector<Box> boxes; // world bounding box per instance

	void build(const std::vector<_ap_model*>& vecModels);
	size_t trianglesCount() const;

	// Bounding box of the visible instances; limited to the selected ones when the set is not empty
	Box bounds(const std::vector<_instance*>& vecSelected) const;

	static bool isVisible(const DrawItem& item);
	static bool isSelected(const _instance* pInstance, const std::vector<_instance*>& vecSelected);
};
