#include "scene.h"

#include "_geometry.h"
#include "_instance.h"
#include "_material.h"

#include <algorithm>

namespace
{
	glm::mat4 toMatrix(const _matrix4x4* pMatrix)
	{
		if (pMatrix == nullptr) {
			return glm::mat4(1.f);
		}

		// Row-vector (Direct3D) convention => columns of the column-vector matrix
		return glm::mat4(
			(float)pMatrix->_11, (float)pMatrix->_12, (float)pMatrix->_13, 0.f,
			(float)pMatrix->_21, (float)pMatrix->_22, (float)pMatrix->_23, 0.f,
			(float)pMatrix->_31, (float)pMatrix->_32, (float)pMatrix->_33, 0.f,
			(float)pMatrix->_41, (float)pMatrix->_42, (float)pMatrix->_43, 1.f);
	}

	glm::vec3 toColor(const _color& color)
	{
		return glm::vec3(color.r(), color.g(), color.b());
	}

	struct Range
	{
		Primitive primitive;
		uint32_t firstIndex;
		uint32_t indexCount;
		glm::vec4 diffuse;
		glm::vec3 ambient;
	};
}

void Scene::build(const std::vector<_ap_model*>& vecModels)
{
	vertices.clear();
	indices.clear();
	items.clear();
	instances.clear();
	boxes.clear();

	for (auto pModel : vecModels) {
		for (auto pGeometry : pModel->getGeometries()) {
			if (!pGeometry->hasGeometry() || pGeometry->isPlaceholder() || !pGeometry->getShow() ||
				pGeometry->getInstances().empty()) {
				continue;
			}

			const int32_t iVertexOffset = (int32_t)vertices.size();
			const uint32_t iVertexLength = pGeometry->getVertexLength();
			const float* pVertices = pGeometry->getVertices();

			Box localBox;
			for (int64_t i = 0; i < pGeometry->getVerticesCount(); i++) {
				const float* pVertex = pVertices + i * iVertexLength;
				vertices.push_back({ { pVertex[0], pVertex[1], pVertex[2] }, { pVertex[3], pVertex[4], pVertex[5] } });
				localBox.add({ pVertex[0], pVertex[1], pVertex[2] });
			}

			std::vector<Range> vecRanges;
			auto addRange = [&](Primitive primitive, _cohort* pCohort, const _material* pMaterial) {
				if (pCohort->indices().empty()) {
					return;
				}

				Range range{ primitive, (uint32_t)indices.size(), (uint32_t)pCohort->indices().size(),
					glm::vec4(0.f, 0.f, 0.f, 1.f), glm::vec3(0.f) };
				if (pMaterial != nullptr) {
					range.diffuse = glm::vec4(toColor(pMaterial->getDiffuseColor()), pMaterial->getA());
					range.ambient = toColor(pMaterial->getAmbientColor());
				}

				indices.insert(indices.end(), pCohort->indices().begin(), pCohort->indices().end());
				vecRanges.push_back(range);
			};

			for (auto pCohort : pGeometry->concFacesCohorts()) {
				addRange(Primitive::Triangles, pCohort, pCohort->getMaterial());
			}
			for (auto pCohort : pGeometry->concFacePolygonsCohorts()) {
				addRange(Primitive::Edges, pCohort, nullptr);
			}
			for (auto pCohort : pGeometry->linesCohorts()) {
				addRange(Primitive::Lines, pCohort, pCohort->getMaterial());
			}
			for (auto pCohort : pGeometry->pointsCohorts()) {
				addRange(Primitive::Points, pCohort, pCohort->getMaterial());
			}

			for (auto pInstance : pGeometry->getInstances()) {
				const glm::mat4 transform = toMatrix(pInstance->getTransformationMatrix());

				instances.push_back(pInstance);

				Box box;
				for (int i = 0; i < 8; i++) {
					const glm::vec3 corner(
						i & 1 ? localBox.max.x : localBox.min.x,
						i & 2 ? localBox.max.y : localBox.min.y,
						i & 4 ? localBox.max.z : localBox.min.z);
					box.add(glm::vec3(transform * glm::vec4(corner, 1.f)));
				}
				boxes.push_back(box);

				for (const auto& range : vecRanges) {
					items.push_back({ range.primitive, range.firstIndex, range.indexCount, iVertexOffset,
						pInstance, pModel, (uint32_t)instances.size(), transform, range.diffuse, range.ambient });
				}
			}
		}
	}
}

size_t Scene::trianglesCount() const
{
	size_t iCount = 0;
	for (const auto& item : items) {
		if (item.primitive == Primitive::Triangles) {
			iCount += item.indexCount / 3;
		}
	}

	return iCount;
}

Box Scene::bounds(const std::vector<_instance*>& vecSelected) const
{
	Box bounds;
	for (size_t i = 0; i < instances.size(); i++) {
		if (!instances[i]->getEnable() || (!vecSelected.empty() && !isSelected(instances[i], vecSelected))) {
			continue;
		}

		bounds.add(boxes[i].min);
		bounds.add(boxes[i].max);
	}

	return bounds;
}

/*static*/ bool Scene::isVisible(const DrawItem& item)
{
	return item.model->getEnable() && item.instance->getEnable();
}

/*static*/ bool Scene::isSelected(const _instance* pInstance, const std::vector<_instance*>& vecSelected)
{
	return std::any_of(vecSelected.begin(), vecSelected.end(), [&](const _instance* pSelected) {
		return pSelected == pInstance || pSelected == pInstance->getOwner();
	});
}
