#include "properties.h"
#include "document.h"

#include "_ap_geometry.h"
#include "_ifc_model.h"
#include "_ifc_property.h"
#include "_ap242_model.h"
#include "_ap242_property.h"

namespace
{
	const SdaiInteger MAX_AGGREGATE_ITEMS = 100;

	std::string str(const char* szText)
	{
		return szText != nullptr ? szText : "";
	}

	std::string instanceLabel(SdaiInstance sdaiInstance)
	{
		return "#" + std::to_string(internalGetP21Line(sdaiInstance)) + " " +
			str(engiGetEntityName(sdaiGetInstanceType(sdaiInstance), sdaiSTRING));
	}

	void setInstance(PropertyNode& node, SdaiInstance sdaiInstance)
	{
		if (sdaiInstance != 0) {
			node.value = instanceLabel(sdaiInstance);
			node.reference = sdaiInstance;
		}
	}

	void setAggregate(PropertyNode& node, SdaiAggr aggr);

	void setADB(PropertyNode& node, SdaiADB adb)
	{
		std::string strTypePath = str(sdaiGetADBTypePath(adb, 0));

		auto sdaiType = sdaiGetADBType(adb);
		switch (sdaiType) {
			case sdaiAGGR:
				{
					SdaiAggr aggr = nullptr;
					sdaiGetADBValue(adb, sdaiAGGR, &aggr);
					setAggregate(node, aggr);
				}
				break;

			case sdaiINSTANCE:
				{
					SdaiInstance sdaiInstance = 0;
					sdaiGetADBValue(adb, sdaiINSTANCE, &sdaiInstance);
					setInstance(node, sdaiInstance);
				}
				break;

			case sdaiSTRING:
				{
					wchar_t* szValue = nullptr;
					sdaiGetADBValue(adb, sdaiUNICODE, &szValue);
					node.value = toUtf8(szValue);
				}
				break;

			default:
				{
					char* szValue = nullptr;
					sdaiGetADBValue(adb, sdaiType == 0 ? sdaiEXPRESSSTRING : sdaiSTRING, &szValue);
					node.value = str(szValue);
				}
				break;
		}

		if (!strTypePath.empty()) {
			node.value = strTypePath + "(" + node.value + ")";
		}
	}

	void setAggregate(PropertyNode& node, SdaiAggr aggr)
	{
		if (aggr == nullptr) {
			return;
		}

		SdaiInteger iCount = sdaiGetMemberCount(aggr);
		node.value = "AGGR (" + std::to_string(iCount) + ")";

		SdaiPrimitiveType sdaiType = 0;
		engiGetAggrType(aggr, &sdaiType);

		for (SdaiInteger i = 0; i < iCount && i < MAX_AGGREGATE_ITEMS; i++) {
			PropertyNode item;
			item.name = "[" + std::to_string(i) + "]";

			switch (sdaiType) {
				case sdaiADB:
					{
						SdaiADB adb = nullptr;
						sdaiGetAggrByIndex(aggr, i, sdaiADB, &adb);
						if (adb != nullptr) {
							setADB(item, adb);
						}
					}
					break;

				case sdaiAGGR:
					{
						SdaiAggr subAggr = nullptr;
						sdaiGetAggrByIndex(aggr, i, sdaiAGGR, &subAggr);
						setAggregate(item, subAggr);
					}
					break;

				case sdaiINSTANCE:
					{
						SdaiInstance sdaiInstance = 0;
						sdaiGetAggrByIndex(aggr, i, sdaiINSTANCE, &sdaiInstance);
						setInstance(item, sdaiInstance);
					}
					break;

				case sdaiSTRING:
					{
						wchar_t* szValue = nullptr;
						sdaiGetAggrByIndex(aggr, i, sdaiUNICODE, &szValue);
						item.value = toUtf8(szValue);
					}
					break;

				default:
					{
						char* szValue = nullptr;
						sdaiGetAggrByIndex(aggr, i, sdaiType == 0 ? sdaiEXPRESSSTRING : sdaiSTRING, &szValue);
						item.value = str(szValue);
					}
					break;
			}

			node.children.push_back(std::move(item));
		}

		if (iCount > MAX_AGGREGATE_ITEMS) {
			node.children.push_back({ "...", "", "", 0, {} });
		}
	}

	std::string attributeDetails(SdaiAttr attr)
	{
		std::string details;
		if (engiIsAttrInverse(attr)) {
			details += "INVERSE ";
		}
		if (engiGetAttrDerived(0, attr)) {
			details += "DERIVED ";
		}

		details += str(engiGetEntityName(engiGetAttrDefiningEntity(attr), sdaiSTRING)) + "." + str(engiGetAttrName(attr)) + " : ";

		if (engiIsAttrOptional(attr)) {
			details += "OPTIONAL ";
		}

		auto aggr = engiGetAttrAggregation(attr);
		while (aggr) {
			enum_express_aggr aggrType = enum_express_aggr::__NONE;
			SdaiInteger cardMin = -1;
			SdaiInteger cardMax = -1;
			bool optional = false;
			bool unique = false;
			engiGetAggregationDefinition(aggr, &aggrType, &cardMin, &cardMax, &optional, &unique, &aggr);

			switch (aggrType) {
				case enum_express_aggr::__ARRAY: details += "ARRAY"; break;
				case enum_express_aggr::__BAG: details += "BAG"; break;
				case enum_express_aggr::__LIST: details += "LIST"; break;
				case enum_express_aggr::__SET: details += "SET"; break;
				default: details += "AGGREGATE"; break;
			}

			details += " [" + (cardMin < 0 ? std::string("*") : std::to_string(cardMin)) + ":" +
				(cardMax < 0 ? std::string("*") : std::to_string(cardMax)) + "] OF " +
				(optional ? "OPTIONAL " : "") + (unique ? "UNIQUE " : "");
		}

		auto szDomain = engiGetAttrDomainName(attr);
		details += str(szDomain);

		return details;
	}

	PropertyNode attributeNode(SdaiInstance sdaiInstance, SdaiEntity entity, SdaiAttr attr, bool bDerived)
	{
		PropertyNode node;

		if (engiIsAttrInverse(attr)) {
			node.name = "inverse ";
		}
		else if (engiGetAttrDerived(entity, attr)) {
			node.name = "derived ";
		}
		node.name += str(engiGetAttrName(attr));
		node.description = attributeDetails(attr);

		auto sdaiType = engiGetInstanceAttrType(sdaiInstance, attr);
		if (!sdaiType && bDerived && engiGetAttrDerived(entity, attr)) {
			sdaiType = sdaiADB;
		}

		switch (sdaiType) {
			case sdaiADB:
				{
					SdaiADB adb = nullptr;
					if (sdaiGetAttr(sdaiInstance, attr, sdaiADB, &adb) && adb) {
						setADB(node, adb);
					}
					else {
						node.value = "$";
					}
				}
				break;

			case sdaiAGGR:
				{
					SdaiAggr aggr = nullptr;
					sdaiGetAttr(sdaiInstance, attr, sdaiAGGR, &aggr);
					setAggregate(node, aggr);
				}
				break;

			case sdaiINSTANCE:
				{
					SdaiInstance sdaiValue = 0;
					sdaiGetAttr(sdaiInstance, attr, sdaiINSTANCE, &sdaiValue);
					setInstance(node, sdaiValue);
				}
				break;

			case sdaiSTRING:
				{
					wchar_t* szValue = nullptr;
					sdaiGetAttr(sdaiInstance, attr, sdaiUNICODE, &szValue);
					node.value = toUtf8(szValue);
				}
				break;

			default:
				{
					char* szValue = nullptr;
					sdaiGetAttr(sdaiInstance, attr, sdaiType == 0 ? sdaiEXPRESSSTRING : sdaiSTRING, &szValue);
					node.value = str(szValue);
				}
				break;
		}

		return node;
	}

	void addAttributes(std::vector<PropertyNode>& vecNodes, SdaiInstance sdaiInstance, SdaiEntity partOfComplex, bool bDerived)
	{
		SdaiEntity entity = sdaiGetInstanceType(sdaiInstance);
		SdaiEntity attrSource = partOfComplex ? partOfComplex : entity;

		SdaiAttr attr = nullptr;
		while ((attr = engiGetEntityAttributeByIterator(attrSource, attr)) != nullptr) {
			if (partOfComplex && engiGetAttrDefiningEntity(attr) != partOfComplex) {
				continue;
			}

			vecNodes.push_back(attributeNode(sdaiInstance, entity, attr, bDerived));
		}
	}
}

std::vector<PropertyNode> getInstanceProperties(_ap_model* pModel, SdaiInstance sdaiInstance)
{
	std::vector<PropertyNode> vecNodes;
	if (pModel == nullptr || sdaiInstance == 0) {
		return vecNodes;
	}

	if (pModel->getAP() == enumAP::IFC) {
		auto pProvider = static_cast<_ifc_model*>(pModel)->getPropertyProvider();
		auto pCollection = pProvider->getPropertySetCollection(sdaiInstance);
		if (pCollection == nullptr) {
			return vecNodes;
		}

		for (auto pPropertySet : pCollection->propertySets()) {
			PropertyNode set;
			set.name = toUtf8(pPropertySet->getName().c_str());

			for (auto pProperty : pPropertySet->properties()) {
				std::string strValue = toUtf8(pProperty->getValue().c_str());
				if (!pProperty->getUnit().empty()) {
					strValue += " " + toUtf8(pProperty->getUnit().c_str());
				}

				set.children.push_back({ toUtf8(pProperty->getName().c_str()), strValue,
					toUtf8(pProperty->getDescription().c_str()), 0, {} });
			}

			vecNodes.push_back(std::move(set));
		}
	}
	else {
		auto pProvider = static_cast<_ap242_model*>(pModel)->getPropertyProvider();
		auto pCollection = pProvider->getPropertyCollection(sdaiInstance);
		if (pCollection == nullptr) {
			return vecNodes;
		}

		for (auto pProperty : pCollection->properties()) {
			PropertyNode property;
			property.name = "property (#" + std::to_string(internalGetP21Line(pProperty->getSdaiInstance())) +
				" = PROPERTY_DEFINITION( ... ))";
			property.children.push_back({ "name", toUtf8(pProperty->getName().c_str()), "", 0, {} });
			property.children.push_back({ "description", toUtf8(pProperty->getDescription().c_str()), "", 0, {} });
			property.children.push_back({ "value", toUtf8(pProperty->getValue().c_str()), "", 0, {} });

			vecNodes.push_back(std::move(property));
		}
	}

	return vecNodes;
}

std::vector<PropertyNode> getInstanceAttributes(SdaiInstance sdaiInstance, bool bDerived)
{
	std::vector<PropertyNode> vecNodes;
	if (sdaiInstance == 0) {
		return vecNodes;
	}

	engiEnableDerivedAttributes(sdaiGetInstanceModel(sdaiInstance), bDerived);

	SdaiEntity entity = sdaiGetInstanceType(sdaiInstance);
	if (engiIsComplexEntity(entity)) {
		SdaiInteger i = 0;
		while (auto parent = engiGetEntityParentEx(entity, i++)) {
			PropertyNode group;
			group.name = str(engiGetEntityName(parent, sdaiSTRING));
			addAttributes(group.children, sdaiInstance, parent, bDerived);
			vecNodes.push_back(std::move(group));
		}
	}
	else {
		addAttributes(vecNodes, sdaiInstance, 0, bDerived);
	}

	return vecNodes;
}
