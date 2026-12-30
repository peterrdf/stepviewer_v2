#pragma once

#include "_ap_mvc.h"

#include <string>
#include <vector>

struct PropertyNode
{
	std::string name;
	std::string value;
	std::string description;
	SdaiInstance reference = 0; // value is an instance whose attributes can be explored
	std::vector<PropertyNode> children;
};

// Property sets (IFC) / property definitions (STEP), same content as the MFC Properties window
std::vector<PropertyNode> getInstanceProperties(_ap_model* pModel, SdaiInstance sdaiInstance);

// EXPRESS attributes of the instance, same content as the MFC Attributes view
std::vector<PropertyNode> getInstanceAttributes(SdaiInstance sdaiInstance, bool bDerived);
