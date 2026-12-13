/**
 * Chestnut Oak Tree Generator
 * Generates a 3D model of a Chestnut Oak tree using RDF Geometry Kernel SDK C++ API
 *
 * Algorithm creates:
 * - Main trunk (cylinder)
 * - Branches (smaller cylinders/cones)
 * - Foliage (cones representing foliage clusters)
 *
 * Parameters:
 * - w, h, d: Tree dimensions (meters)
 * - x, y, z: Location coordinates (meters, Z is up axis)
 */

#include "_host.h"
#include "chestnut_oak_tree.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>

/**
 * Generates a Chestnut Oak tree model using C++ API
 *
 * @param params Tree generation parameters
 * @return OwlModel handle to the created model
 */
OwlModel GenerateChestnutOakTree(const TreeParameters& params) {
    // Step 1: Create the model
    OwlModel model = CreateModel();
    if (!model) {
        fprintf(stderr, "Failed to create model\n");
        return 0;
    }

    // Step 2: Set format settings for vertex data
    // X, Y, Z, Nx, Ny, Nz, Tx, Ty, Ambient, Diffuse, Emissive, Specular,
    // Tnx, Tny, Tnz, Bnx, Bny, Bnz
    // (Tx, Ty - bit 6; Normal vectors - bit 5,
    //  Diffuse, Emissive, Specular - bit 25, 26 & 27,
    //  Tangent vectors - bit 28, Binormal vectors - bit 29)
    std::string strSettings = "111111000000001011000001110001";
    std::bitset<64> bitSettings(strSettings);
    int64_t iSettings = bitSettings.to_ulong();

    std::string strMask = "11111111111111111011011101110111";
    std::bitset<64> bitMask(strMask);
    int64_t iMask = bitMask.to_ulong();

    SetFormatSettings(model, iSettings, iMask);

    // Step 3: Create materials
    // Material for trunk and branches (brownish)
    GEOM::ColorComponent trunkAmbientComp(GEOM::ColorComponent::Create(model));
    if (trunkAmbientComp) {
        trunkAmbientComp.set_R(0.4);
        trunkAmbientComp.set_G(0.3);
        trunkAmbientComp.set_B(0.2);
        trunkAmbientComp.set_W(1.0);

        GEOM::ColorComponent trunkDiffuseComp(GEOM::ColorComponent::Create(model));
        if (trunkDiffuseComp) {
            trunkDiffuseComp.set_R(0.5);
            trunkDiffuseComp.set_G(0.35);
            trunkDiffuseComp.set_B(0.25);
            trunkDiffuseComp.set_W(1.0);

            GEOM::Material trunkMaterial(GEOM::Material::Create(model));
            if (trunkMaterial) {
                trunkMaterial.set_color(trunkAmbientComp);
                // Note: Materials can also have textures, but omitted for simplicity
            }
        }
    }

    // Material for foliage (greenish)
    GEOM::ColorComponent foliageAmbientComp(GEOM::ColorComponent::Create(model));
    if (foliageAmbientComp) {
        foliageAmbientComp.set_R(0.3);
        foliageAmbientComp.set_G(0.5);
        foliageAmbientComp.set_B(0.3);
        foliageAmbientComp.set_W(1.0);

        GEOM::ColorComponent foliageDiffuseComp(GEOM::ColorComponent::Create(model));
        if (foliageDiffuseComp) {
            foliageDiffuseComp.set_R(0.4);
            foliageDiffuseComp.set_G(0.6);
            foliageDiffuseComp.set_B(0.4);
            foliageDiffuseComp.set_W(1.0);

            GEOM::Material foliageMaterial(GEOM::Material::Create(model));
            if (foliageMaterial) {
                foliageMaterial.set_color(foliageAmbientComp);
            }
        }
    }

    // Step 4: Create trunk
    GEOM::Cylinder trunk(GEOM::Cylinder::Create(model));
    if (trunk) {
        // Set trunk properties
        trunk.set_radius(params.width * 0.15);
        trunk.set_length(params.height * 0.4);
        trunk.set_segmentationParts(12);

        // Apply trunk material
        int64_t trunkMaterialHandle = trunkMaterial;
        if (trunkMaterialHandle) {
            trunk.set_material(trunkMaterial);
        }

        // Step 5: Apply position transformation for trunk
        GEOM::Transformation trunkTransform(GEOM::Transformation::Create(model));
        if (trunkTransform) {
            // Create matrix instance
            GEOM::Matrix trunkMatrix(GEOM::Matrix::Create(model));
            if (trunkMatrix) {
                // Set translation (_41, _42, _43)
                trunkMatrix.set__41(params.positionX);
                trunkMatrix.set__42(params.positionY);
                trunkMatrix.set__43(params.positionZ);

                // Link geometry to transformation
                trunkTransform.set_object(trunk);

                // Set matrix property
                trunkTransform.set_matrix(trunkMatrix);
            }
        }
    }

    // Step 6: Create branches
    // Branches grow from trunk at different heights and angles
    int64_t branchMaterialHandle = trunkMaterialHandle;

    for (int i = 0; i < params.branchCount; i++) {
        // Calculate branch properties based on parameters
        double branchHeight = (i * params.height) / params.branchCount;
        double branchRadius = params.width * 0.05 * (1.0 - (i / params.branchCount) * 0.5);
        double branchLength = params.height * 0.2 * (1.0 - (i / params.branchCount) * 0.3);

        // Branch starts near trunk top
        double startY = params.positionZ + (params.height * 0.3) + branchHeight * 0.5;
        double startX = params.positionX;

        // Calculate branch end position (outward from trunk center)
        double angle = 2 * M_PI * i / params.branchCount;
        double endX = startX + cos(angle) * branchLength * 0.3;
        double endY = params.positionY + sin(angle) * branchLength * 0.3;
        double endZ = startY;

        // Create branch instance
        GEOM::Cylinder branch(GEOM::Cylinder::Create(model));
        if (branch) {
            // Set branch geometry properties
            branch.set_radius(branchRadius);
            branch.set_length(branchLength);
            branch.set_segmentationParts(8);

            // Apply trunk material to branches
            if (branchMaterialHandle) {
                branch.set_material(branchMaterialHandle);
            }

            // Create branch transformation
            GEOM::Transformation branchTransform(GEOM::Transformation::Create(model));
            if (branchTransform) {
                // Create matrix for branch position and orientation
                GEOM::Matrix branchMatrix(GEOM::Matrix::Create(model));
                if (branchMatrix) {
                    // Translation (_41, _42, _43)
                    branchMatrix.set__41(endX);
                    branchMatrix.set__42(endY);
                    branchMatrix.set__43(endZ);

                    // Link geometry to transformation
                    branchTransform.set_object(branch);

                    // Set matrix property
                    branchTransform.set_matrix(branchMatrix);
                }
            }
        }
    }

    // Step 7: Create foliage (cones for tree canopy)
    // Foliage grows at branch ends or distributed in canopy
    int64_t foliageMaterialHandle = foliageMaterialHandle;

    for (int i = 0; i < params.foliageCount; i++) {
        // Calculate foliage properties
        double foliageHeight = params.height * 0.5;
        double foliageRadius = params.width * 0.4 * (1.0 + (i % 5) * 0.1);

        // Determine position - can be near branches or distributed in canopy
        double angle1 = 2 * M_PI * i / (params.foliageCount * 0.5);
        double angle2 = 2 * M_PI * (i + params.foliageCount) / (params.foliageCount * 0.5);

        double canopyX = params.positionX + cos(angle1) * params.width * 0.6;
        double canopyY = params.positionY + sin(angle1) * params.width * 0.6;
        double canopyZ = params.positionZ + params.height * 0.6;

        // Create foliage instance
        GEOM::Cone foliage(GEOM::Cone::Create(model));
        if (foliage) {
            // Set foliage geometry properties
            foliage.set_radius(foliageRadius);
            foliage.set_height(foliageHeight);
            foliage.set_segmentationParts(16);

            // Apply foliage material
            if (foliageMaterialHandle) {
                foliage.set_material(foliageMaterialHandle);
            }

            // Create foliage transformation
            GEOM::Transformation foliageTransform(GEOM::Transformation::Create(model));
            if (foliageTransform) {
                // Create matrix for foliage position and orientation
                GEOM::Matrix foliageMatrix(GEOM::Matrix::Create(model));
                if (foliageMatrix) {
                    // Translation (_41, _42, _43)
                    foliageMatrix.set__41(canopyX);
                    foliageMatrix.set__42(canopyY);
                    foliageMatrix.set__43(canopyZ);

                    // Link geometry to transformation
                    foliageTransform.set_object(foliage);

                    // Set matrix property
                    foliageTransform.set_matrix(foliageMatrix);
                }
            }
        }
    }

    return model;
}

/**
 * Saves the model to a file
 *
 * @param model Model handle
 * @param filePath Output file path
 * @return 0 on success, -1 on failure
 */
int SaveModel(OwlModel model, const char* filePath) {
    if (!model || !filePath) {
        return -1;
    }

    if (SaveModelW(model, filePath) == 0) {
        printf("Model saved to: %s\n", filePath);
        return 0;
    } else {
        fprintf(stderr, "Failed to save model to: %s\n", filePath);
        return -1;
    }
}

/**
 * Example usage function
 */
void ExampleUsage() {
    // Define tree parameters
    TreeParameters params;

    // Set dimensions (in meters)
    params.width = 3.0;
    params.height = 10.0;
    params.depth = 3.0;
    params.positionX = 0.0;
    params.positionY = 0.0;
    params.positionZ = 0.0;
    params.trunkScale = 1.0;
    params.branchCount = 6;
    params.foliageCount = 24;

    // Generate the tree model
    OwlModel model = GenerateChestnutOakTree(params);

    if (model) {
        // Save the model
        SaveModel(model, "chestnut_oak_tree.rdf");

        // Close the model when done
        CloseModel(model);
    } else {
        fprintf(stderr, "Failed to generate tree model\n");
    }
}

/**
 * Main entry point with command-line argument parsing
 */
int main(int argc, char* argv[]) {
    // Default parameters
    double width = 3.0;
    double height = 10.0;
    double depth = 3.0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    int branchCount = 6;
    int foliageCount = 24;
    const char* outputFile = "chestnut_oak_tree.rdf";

    // Parse command-line arguments
    if (argc > 1) {
        width = atof(argv[1]);
    }
    if (argc > 2) {
        height = atof(argv[2]);
    }
    if (argc > 3) {
        depth = atof(argv[3]);
    }
    if (argc > 4) {
        x = atof(argv[4]);
    }
    if (argc > 5) {
        y = atof(argv[5]);
    }
    if (argc > 6) {
        z = atof(argv[6]);
    }
    if (argc > 7) {
        outputFile = argv[7];
    }

    // Set tree parameters
    TreeParameters params;
    params.width = width;
    params.height = height;
    params.depth = depth;
    params.positionX = x;
    params.positionY = y;
    params.positionZ = z;
    params.trunkScale = 1.0;
    params.branchCount = branchCount;
    params.foliageCount = foliageCount;

    printf("Generating Chestnut Oak Tree:\n");
    printf("  Width: %.2f m\n", width);
    printf("  Height: %.2f m\n", height);
    printf("  Depth: %.2f m\n", depth);
    printf("  Location: (%.2f, %.2f, %.2f)\n", x, y, z);
    printf("  Branches: %d\n", branchCount);
    printf("  Foliage: %d\n", foliageCount);

    // Generate the tree model
    OwlModel model = GenerateChestnutOakTree(params);

    if (model) {
        // Save the model
        if (SaveModel(model, outputFile) == 0) {
            printf("Success!\n");
            CloseModel(model);
            return 0;
        } else {
            fprintf(stderr, "Failed to save model\n");
            CloseModel(model);
            return 1;
        }
    } else {
        fprintf(stderr, "Failed to generate tree model\n");
        return 1;
    }
}