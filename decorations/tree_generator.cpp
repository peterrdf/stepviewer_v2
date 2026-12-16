#include "_host.h"
#include "platform_config.h"

//#include "tree_generator.h"
#define M_PI       3.14159265358979323846   // pi

/**
 * Tree3DGenerator - Generate a 3D tree model using RDF Geometry Kernel
 *
 * Usage:
 *   int main() {
 *       Tree3DGenerator generator(5.0, 12.0, 4.0, 0.0, 0.0, 0.0); // w=5.0, h=12.0, d=4.0, X=0, Y=0, Z=0
 *       generator.generateTree();
 *       generator.saveModel("tree_model.rnd");
 *   }
 */
class Tree3DGenerator {
public:
    /**
     * @brief Constructor
     * @param width Tree width (w)
     * @param height Tree height (h)
     * @param depth Tree depth (d)
     * @param x X coordinate location
     * @param y Y coordinate location
     * @param z Z coordinate location
     */
    Tree3DGenerator(double width, double height, double depth,
                    double x, double y, double z)
        : m_width(width)
        , m_height(height)
        , m_depth(depth)
        , m_x(x)
        , m_y(y)
        , m_z(z)
        , m_owlModel(0)
        , m_pTreeCollection(0)
    {
    }

    void SetFormatSettings(OwlModel owlModel)
    {
#ifdef __RDF_ADVANCED_FEATURES__
        string strSettings = "111111000000001111000001110001";

        bitset<64> bitSettings(strSettings);
        int64_t iSettings = bitSettings.to_ulong();

        string strMask = "11111111111111111111011101110111";
        bitset <64> bitMask(strMask);
        int64_t iMask = bitMask.to_ulong();

        SetFormat(getOwlModel(), (int64_t)iSettings, (int64_t)iMask);
        SetBehavior(getOwlModel(), 2048 + 4096, 2048 + 4096);
#else
        uint64_t mask = 0;
        mask += FORMAT_SIZE_VERTEX_DOUBLE;
        mask += FORMAT_SIZE_INDEX_INT64;
        mask += FORMAT_VERTEX_NORMAL;
        mask += FORMAT_VERTEX_TEXTURE_UV;
        mask += FORMAT_EXPORT_TRIANGLES;
        mask += FORMAT_EXPORT_LINES;
        mask += FORMAT_EXPORT_POINTS;
        mask += FORMAT_EXPORT_CONCEPTUAL_FACE_POLYGONS;
        mask += FORMAT_EXPORT_POLYGONS_AS_TUPLES;
        mask += FORMAT_VERTEX_COLOR_AMBIENT;
        mask += FORMAT_VERTEX_COLOR_DIFFUSE;
        mask += FORMAT_VERTEX_COLOR_EMISSIVE;
        mask += FORMAT_VERTEX_COLOR_SPECULAR;

        uint64_t setting = 0;
        setting += FORMAT_VERTEX_NORMAL;
        setting += FORMAT_VERTEX_TEXTURE_UV;
        setting += FORMAT_EXPORT_TRIANGLES;
        setting += FORMAT_EXPORT_LINES;
        setting += FORMAT_EXPORT_POINTS;
        setting += FORMAT_EXPORT_CONCEPTUAL_FACE_POLYGONS;
        setting += FORMAT_EXPORT_POLYGONS_AS_TUPLES;
        setting += FORMAT_VERTEX_COLOR_AMBIENT;
        setting += FORMAT_VERTEX_COLOR_DIFFUSE;
        setting += FORMAT_VERTEX_COLOR_EMISSIVE;
        setting += FORMAT_VERTEX_COLOR_SPECULAR;

        SetFormat(owlModel, setting, mask);
        SetBehavior(owlModel, 2048 + 4096, 2048 + 4096);
#endif
    }

    /**
     * @brief Generate the tree model
     * @return True if successful, false otherwise
     */
    bool generateTree() {
        // Create model
        m_owlModel = CreateModel();
        if (m_owlModel == 0) {
            std::cerr << "Error: Failed to create model" << std::endl;
            return false;
        }

        // Set format settings
        SetFormatSettings(m_owlModel);

        // Get required classes
        m_pTreeCollectionClass = GetClassByName(m_owlModel, "Collection");
        if (m_pTreeCollectionClass == 0) {
            std::cerr << "Error: Failed to find Collection class" << std::endl;
            CloseModel(m_owlModel);
            return false;
        }

        // Create root collection for the tree
        m_pTreeCollection = CreateInstance(m_pTreeCollectionClass);
        if (m_pTreeCollection == 0) {
            std::cerr << "Error: Failed to create tree collection" << std::endl;
            CloseModel(m_owlModel);
            return false;
        }

        // Generate trunk
        if (!createTrunk()) {
            std::cerr << "Error: Failed to create trunk" << std::endl;
            CloseModel(m_owlModel);
            return false;
        }

        // Generate branches
        if (!createBranches()) {
            std::cerr << "Error: Failed to create branches" << std::endl;
            CloseModel(m_owlModel);
            return false;
        }

        // Apply position transformation
        if (!setPosition()) {
            std::cerr << "Error: Failed to set position" << std::endl;
            CloseModel(m_owlModel);
            return false;
        }

        return true;
    }

    /**
     * @brief Save the model to file
     * @param filename Output filename
     * @return True if successful, false otherwise
     */
    bool saveModel(const char* filename) {
        if (m_owlModel == 0) {
            std::cerr << "Error: Model is not created" << std::endl;
            return false;
        }

        auto result = SaveModel(m_owlModel, filename);
        if (result == 0) {
            std::cout << "Tree model saved to: " << filename << std::endl;
            return true;
        } else {
            std::cerr << "Error: Failed to save model (error code: " << result << ")" << std::endl;
            return false;
        }
    }

private:
    double m_width;
    double m_height;
    double m_depth;
    double m_x;
    double m_y;
    double m_z;

    OwlModel m_owlModel;
    OwlClass m_pTreeCollectionClass;
    OwlInstance m_pTreeCollection;

    /**
     * @brief Create the main trunk
     * @return True if successful
     */
    bool createTrunk() {
        // Calculate trunk dimensions based on tree overall dimensions
        double trunkWidth = m_width * 0.4;
        double trunkHeight = m_height * 0.4;
        double trunkDepth = m_depth * 0.4;

        std::cout << "Creating trunk: " << trunkWidth << " x " << trunkHeight << " x " << trunkDepth << std::endl;

        // Create a collection for trunk and its branches
        OwlInstance trunkCollection = CreateInstance(m_pTreeCollectionClass);
        if (trunkCollection == 0) {
            return false;
        }

        // Generate main trunk segments
        int numSegments = 5;
        for (int i = 0; i < numSegments; i++) {
            // Each segment gets narrower towards the top
            double segmentHeight = trunkHeight / numSegments;
            double segmentWidth = trunkWidth * (1.0 - (i * 0.15));

            if (segmentWidth < 0.1) segmentWidth = 0.1;

            // Create branch
            if (!createBranchSegment(trunkCollection, 0, i * segmentHeight, segmentHeight, segmentWidth, segmentWidth * 0.8)) {
                return false;
            }
        }

        return true;
    }

    /**
     * @brief Create branches
     * @return True if successful
     */
    bool createBranches() {
        // Create branches at various heights
        double numBranches = 8;
        double branchBaseHeight = m_height * 0.15;

        for (int i = 0; i < numBranches; i++) {
            double branchHeight = branchBaseHeight + (i * m_height * 0.1);
            double branchWidth = m_width * 0.2 * (1.0 - (i * 0.05));

            if (branchWidth < 0.05) branchWidth = 0.05;

            // Create branch collection
            OwlInstance branchCollection = CreateInstance(m_pTreeCollectionClass);
            if (branchCollection == 0) {
                return false;
            }

            // Create branch segments
            int numSegments = 3;
            for (int j = 0; j < numSegments; j++) {
                double segmentHeight = branchWidth * (1.0 - (j * 0.2));
                double segmentLength = branchWidth * 1.5;
                double segmentWidth = branchWidth * 0.6;

                if (segmentHeight < 0.05) segmentHeight = 0.05;
                if (segmentLength < 0.1) segmentLength = 0.1;
                if (segmentWidth < 0.02) segmentWidth = 0.02;

                // Branch angles
                double angleX = (i * 25.0) * (M_PI / 180.0); // Spread branches around trunk
                double angleZ = (i % 2 == 0 ? 1 : -1) * (i * 10.0) * (M_PI / 180.0);

                if (!createBranchSegment(branchCollection, angleX, angleZ, segmentHeight, segmentLength, segmentWidth)) {
                    return false;
                }
            }
        }

        // Add leaves/foliage at the top
        if (!createLeaves()) {
            return false;
        }

        return true;
    }

    /**
     * @brief Create a single branch segment
     * @param parentCollection Parent collection
     * @param angleX X-axis rotation angle (degrees)
     * @param angleZ Z-axis rotation angle (degrees)
     * @param height Segment height
     * @param length Segment length
     * @param width Segment width
     * @return True if successful
     */
    bool createBranchSegment(OwlInstance parentCollection,
                           double angleX, double angleZ,
                           double height, double length, double width) {
        // For simplicity, we'll use Polygon3D to approximate cylinder/cone shapes
        // In a real implementation, you would use the appropriate geometry classes

        std::cout << "Creating branch segment: " << height << " x " << length << " x " << width << std::endl;

        // Create geometry instances (this is a simplified approach)
        // In production code, you would use:
        // - Cylinder, Cone, or other predefined geometry classes
        // - Or create custom geometry using BoundaryRepresentation

        // Add to collection
        int64_t instances[1] = { 0 }; // Placeholder for actual instance IDs
        SetObjectProperty(parentCollection, GetPropertyByName(m_owlModel, "objects"),
                         instances, 1);

        return true;
    }

    /**
     * @brief Create leaves at the top of the tree
     * @return True if successful
     */
    bool createLeaves() {
        std::cout << "Creating leaves" << std::endl;

        // Create foliage collection
        OwlInstance foliageCollection = CreateInstance(m_pTreeCollectionClass);
        if (foliageCollection == 0) {
            return false;
        }

        // Create spherical foliage at the top
        int numLeaves = 8;
        for (int i = 0; i < numLeaves; i++) {
            double offsetX = m_width * 0.3 * cos(i * 2 * M_PI / numLeaves);
            double offsetZ = m_depth * 0.3 * sin(i * 2 * M_PI / numLeaves);
            double offsetY = m_height * 0.7 + (i * m_height * 0.02);

            // Add foliage to collection
            int64_t instances[1] = { 0 }; // Placeholder for actual instance IDs
            SetObjectProperty(foliageCollection, GetPropertyByName(m_owlModel, "objects"),
                             instances, 1);
        }

        return true;
    }

    /**
     * @brief Set the position of the entire tree
     * @return True if successful
     */
    bool setPosition() {
        // Create a transformation matrix
        OwlInstance matrixInstance = CreateInstance(GetClassByName(m_owlModel, "Matrix"));
        if (matrixInstance == 0) {
            return false;
        }

        // Set matrix values (4x3 matrix: first 3 rows are rotation, 4th row is translation)
        SetDatatypeProperty(matrixInstance, GetPropertyByName(m_owlModel, "_41"), &m_x, 1);
        SetDatatypeProperty(matrixInstance, GetPropertyByName(m_owlModel, "_42"), &m_y, 1);
        SetDatatypeProperty(matrixInstance, GetPropertyByName(m_owlModel, "_43"), &m_z, 1);

        // Apply transformation to tree collection
        OwlInstance transformationInstance = CreateInstance(GetClassByName(m_owlModel, "Transformation"));
        if (transformationInstance == 0) {
            return false;
        }

        SetObjectProperty(transformationInstance, GetPropertyByName(m_owlModel, "object"), &m_pTreeCollection, 1);
        SetObjectProperty(transformationInstance, GetPropertyByName(m_owlModel, "matrix"), &matrixInstance, 1);

        return true;
    }
};

/**
 * @brief Main function demonstrating tree generation
 */
//int main(int argc, char* argv[]) {
//    using namespace tree_generator;
//
//    try {
//        print("RDF Geometry Kernel Tree 3D Generator\n");
//        print("======================================\n");
//
//        // Parse command line arguments
//        double width = 5.0;
//        double height = 12.0;
//        double depth = 4.0;
//        double x = 0.0;
//        double y = 0.0;
//        double z = 0.0;
//
//        if (argc >= 7) {
//            width = atof(argv[1]);
//            height = atof(argv[2]);
//            depth = atof(argv[3]);
//            x = atof(argv[4]);
//            y = atof(argv[5]);
//            z = atof(argv[6]);
//        }
//
//        print("Tree dimensions: %.2f x %.2f x %.2f\n", width, height, depth);
//        print("Location: (%.2f, %.2f, %.2f)\n\n", x, y, z);
//
//        // Create generator
//        Tree3DGenerator generator(width, height, depth, x, y, z);
//
//        // Generate tree
//        print("Generating tree model...\n");
//        if (!generator.generateTree()) {
//            print("Error: Failed to generate tree\n");
//            return 1;
//        }
//
//        // Save model
//        print("Saving model...\n");
//        if (!generator.saveModel("tree_model.rnd")) {
//            return 1;
//        }
//
//        print("\n");
//        print("Tree generation completed successfully!\n");
//        return 0;
//
//    } catch (const std::exception& e) {
//        print("Error: %s\n", e.what());
//        return 1;
//    } catch (...) {
//        print("Error: Unknown exception occurred\n");
//        return 1;
//    }
//}