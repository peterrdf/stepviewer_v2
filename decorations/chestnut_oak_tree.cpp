#include "_host.h"
#include <iostream>
#include <vector>
#include "engine.h"
#include "geom.h"
#include "chestnut_oak_tree.h"

using namespace GEOM;

// Function to create a Chestnut Oak tree with specified dimensions
// Parameters:
//   w, h, d: width, height, depth of the tree (in some unit)
//   x, y, z: location coordinates for the tree
void createChestnutOakTree(OwlModel model, double w, double h, double d, double x, double y, double z) {
    // Validate input parameters
    if (w <= 0 || h <= 0 || d <= 0) {
        std::cerr << "Error: Invalid tree dimensions. All dimensions must be positive." << std::endl;
        return;
    }

    // Create a material for the trunk (brown color)
    auto trunkColor = Color::Create(model);
    if (!trunkColor) {
        std::cerr << "Error creating trunk color" << std::endl;
        return;
    }

    auto trunkAmbient = ColorComponent::Create(model);
    if (!trunkAmbient) {
        std::cerr << "Error creating trunk ambient component" << std::endl;
        return;
    }

    trunkAmbient.set_R(0.5);
    trunkAmbient.set_G(0.3);
    trunkAmbient.set_B(0.1);
    trunkAmbient.set_W(1.0);
    trunkColor.set_ambient(trunkAmbient);

    auto trunkMaterial = Material::Create(model);
    if (!trunkMaterial) {
        std::cerr << "Error creating trunk material" << std::endl;
        return;
    }
    trunkMaterial.set_color(trunkColor);

    // Create the trunk as a cylinder
    auto trunk = Cylinder::Create(model, "ChestnutOakTrunk");
    if (!trunk) {
        std::cerr << "Error creating trunk cylinder" << std::endl;
        return;
    }

    trunk.set_material(trunkMaterial);
    trunk.set_radius(w * 0.1);  // Trunk radius
    trunk.set_length(h * 0.4);  // Trunk height (40% of total height)
    trunk.set_segmentationParts(24);  // Smooth surface

    // Create the canopy as a combination of spheres and cones
    auto canopyColor = Color::Create(model);
    if (!canopyColor) {
        std::cerr << "Error creating canopy color" << std::endl;
        return;
    }

    auto canopyAmbient = ColorComponent::Create(model);
    if (!canopyAmbient) {
        std::cerr << "Error creating canopy ambient component" << std::endl;
        return;
    }

    canopyAmbient.set_R(0.1);
    canopyAmbient.set_G(0.5);
    canopyAmbient.set_B(0.1);
    canopyAmbient.set_W(1.0);
    canopyColor.set_ambient(canopyAmbient);

    auto canopyMaterial = Material::Create(model);
    if (!canopyMaterial) {
        std::cerr << "Error creating canopy material" << std::endl;
        return;
    }
    canopyMaterial.set_color(canopyColor);

    // Create the main canopy sphere
    auto mainCanopy = Sphere::Create(model, "MainCanopy");
    if (!mainCanopy) {
        std::cerr << "Error creating main canopy sphere" << std::endl;
        return;
    }

    mainCanopy.set_material(canopyMaterial);
    mainCanopy.set_radius(w * 0.3);  // Canopy radius

    // Create a smaller sphere for the top of the canopy
    auto topCanopy = Sphere::Create(model, "TopCanopy");
    if (!topCanopy) {
        std::cerr << "Error creating top canopy sphere" << std::endl;
        return;
    }

    topCanopy.set_material(canopyMaterial);
    topCanopy.set_radius(w * 0.25);  // Smaller canopy radius

    // Create a cone for the upper part of the canopy
    auto upperCanopy = Cone::Create(model, "UpperCanopy");
    if (!upperCanopy) {
        std::cerr << "Error creating upper canopy cone" << std::endl;
        return;
    }

    upperCanopy.set_material(canopyMaterial);
    upperCanopy.set_radius(w * 0.2);  // Base radius
    upperCanopy.set_height(h * 0.3);  // Height (30% of total height)
    upperCanopy.set_segmentationParts(24);  // Smooth surface

    // Position the tree components in 3D space using transformation properties
    // Trunk position (centered at location)
    trunk.set_x(x);
    trunk.set_y(y);
    trunk.set_z(z - h * 0.2);  // Place trunk lower

    // Main canopy position
    mainCanopy.set_x(x);
    mainCanopy.set_y(y);
    mainCanopy.set_z(z + h * 0.15);  // Position above trunk

    // Top canopy position
    topCanopy.set_x(x);
    topCanopy.set_y(y);
    topCanopy.set_z(z + h * 0.4);  // Position above main canopy

    // Upper canopy position (on top)
    upperCanopy.set_x(x);
    upperCanopy.set_y(y);
    upperCanopy.set_z(z + h * 0.55);  // Position at the top of the tree
}

// Main function to demonstrate creating a Chestnut Oak tree
int main() {
    // Initialize the geometry kernel
    const char* revision = nullptr;
    int64_t rev = GetRevision(&revision);
    std::cout << "RDF Geometry Kernel Revision: " << rev << std::endl;
    if (revision) {
        std::cout << "Revision timestamp: " << revision << std::endl;
    }

    // Check if the SDK is properly licensed
    int64_t protection = GetProtection();
    if (protection < 0) {
        std::cerr << "Error: SDK is not properly licensed." << std::endl;
        return -1;
    } else if (protection == 0) {
        std::cout << "Warning: No protection active (SDK may be in demo mode)." << std::endl;
    } else {
        std::cout << "SDK is licensed for " << protection << " more days." << std::endl;
    }

    // Create a model
    OwlModel model = CreateModel();
    if (model == 0) {
        std::cerr << "Failed to create model" << std::endl;
        return -1;
    }

    // Set character serialization for ASCII
    SetCharacterSerialization(model, 0, 0, true);

    // Create a Chestnut Oak tree with dimensions and location
    double width = 2.0;
    double height = 8.0;
    double depth = 2.0;
    double posX = 0.0;
    double posY = 0.0;
    double posZ = 0.0;

    createChestnutOakTree(model, width, height, depth, posX, posY, posZ);

    // Save the model to a file
    const char* filename = "chestnut_oak_tree.rdf";
    int64_t result = SaveModel(model, filename);
    if (result == 0) {
        std::cout << "Successfully saved Chestnut Oak tree model to " << filename << std::endl;
    } else {
        std::cerr << "Failed to save model. Error code: " << result << std::endl;
    }

    // Close the model
    CloseModel(model);

    return 0;
}