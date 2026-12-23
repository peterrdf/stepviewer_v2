// TreeGenerator.cpp
// Implementation of TreeGenerator using RDF Geometry Kernel SDK.

#include "_host.h"
#include "TreeGenerator.h"

TreeGenerator::TreeGenerator()
    : rng_(std::random_device{}()),
      angleDist_(-M_PI / 4.0, M_PI / 4.0) // +/-45 degrees
{
    // Create a new model.
    model_ = CreateModel();
    if (!model_) return; // model creation failed.

    // Cache commonly used classes.
    classCylinder_ = GetClassByName(model_, "Cylinder");
    classTransformation_ = GetClassByName(model_, "Transformation");
    classCollection_ = GetClassByName(model_, "Collection");

    // Cache properties.
    propertyLength_ = GetPropertyByName(model_, "length");
    propertyRadius_ = GetPropertyByName(model_, "radius");
    propertySegmentation_ = GetPropertyByName(model_, "segmentationParts");
    propertyMatrix_ = GetPropertyByName(model_, "matrix");
    propertyObject_ = GetPropertyByName(model_, "object");
    propertyObjects_ = GetPropertyByName(model_, "objects");

    // Create a root collection to hold all transformations.
    rootCollection_ = CreateInstance(classCollection_, (const char*)nullptr);
}

TreeGenerator::~TreeGenerator() {
    if (model_) {
        CloseModel(model_);
    }
}

bool TreeGenerator::generate(double w, double h, double d,
                             double x, double y, double z,
                             const char* outputPath) {
    if (!model_) return false;

    // Create the trunk cylinder.
    int64_t trunk = createCylinder(h, w, 16);

    // Identity matrix for trunk (upright along Y, positioned at base).
    double trunkMatrix[12] = {
        1, 0, 0,
        0, 1, 0,
        0, 0, 1,
        x, y, z
    };
    int64_t trunkTransform = createTransformation(trunkMatrix);
    // Link trunk cylinder to its transformation.
    SetObjectProperty(trunkTransform, propertyObject_, &trunk, 1);
    // Add transformation to the root collection.
    SetObjectProperty(rootCollection_, propertyObjects_, &trunkTransform, 1);

    // Recursively add branches starting from the top of the trunk.
    addBranch(h * lengthFactor_, w * radiusFactor_,
              x, y + h, z, // top of trunk
              1);

    // Save model to file.
    SaveModel(model_, outputPath);
    return true;
}

void TreeGenerator::addBranch(double length, double radius,
                              double posX, double posY, double posZ,
                              int depth) {
    if (depth > maxDepth_ || length < minLength_) return;

    // Create cylinder for this branch.
    int64_t branch = createCylinder(length, radius, 12);

    // Random orientation.
    double yaw = angleDist_(rng_);
    double pitch = angleDist_(rng_);
    double matrix[12];
    computeMatrix(yaw, pitch, posX, posY, posZ, matrix);

    int64_t transform = createTransformation(matrix);
    SetObjectProperty(transform, propertyObject_, &branch, 1);
    SetObjectProperty(rootCollection_, propertyObjects_, &transform, 1);

    // Compute end point of this branch (approximate: move along local Y by length).
    // For simplicity we ignore rotation for the end point and just add length on Y.
    double childX = posX;
    double childY = posY + length;
    double childZ = posZ;

    // Spawn two sub‑branches.
    addBranch(length * lengthFactor_, radius * radiusFactor_, childX, childY, childZ, depth + 1);
    addBranch(length * lengthFactor_, radius * radiusFactor_, childX, childY, childZ, depth + 1);
}

int64_t TreeGenerator::createCylinder(double length, double radius, int segmentation) {
    int64_t cyl = CreateInstance(classCylinder_, (const char*)nullptr);
    // Set geometry attributes.
    SetDatatypeProperty(cyl, propertyLength_, length);
    SetDatatypeProperty(cyl, propertyRadius_, radius);
    SetDatatypeProperty(cyl, propertySegmentation_, (int64_t)segmentation);
    return cyl;
}

int64_t TreeGenerator::createTransformation(const double* matrix12) {
    int64_t trans = CreateInstance(classTransformation_, (const char*)nullptr);
    SetDatatypeProperty(trans, propertyMatrix_, matrix12, 12);
    return trans;
}

void TreeGenerator::computeMatrix(double yaw, double pitch,
                                 double tx, double ty, double tz,
                                 double* outMatrix12) {
    // Rotation around Y (yaw).
    double cy = std::cos(yaw);
    double sy = std::sin(yaw);
    // Rotation around X (pitch).
    double cp = std::cos(pitch);
    double sp = std::sin(pitch);

    // Combined rotation R = R_y * R_x.
    // Row‑major 3×3 part.
    outMatrix12[0] = cy;            // r11
    outMatrix12[1] = 0;             // r12
    outMatrix12[2] = sy;            // r13
    outMatrix12[3] = sp * -sy;      // r21
    outMatrix12[4] = cp;            // r22
    outMatrix12[5] = sp * cy;       // r23
    outMatrix12[6] = cp * -sy;      // r31
    outMatrix12[7] = -sp;           // r32
    outMatrix12[8] = cp * cy;       // r33
    // Translation.
    outMatrix12[9] = tx;
    outMatrix12[10] = ty;
    outMatrix12[11] = tz;
}
