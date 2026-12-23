// TreeGenerator.cpp
// Implementation of TreeGenerator using RDF Geometry Kernel SDK.

#include "_host.h"
#include "TreeGenerator.h"
#include "_3DUtils.h"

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
    classMatrix_ = GetClassByName(model_, "Matrix");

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
    // Create a transformation instance.
    int64_t trans = CreateInstance(classTransformation_, (const char*)nullptr);
    // Create a Matrix instance.
    int64_t matrixInst = CreateInstance(classMatrix_, (const char*)nullptr);
    // Property names for matrix components.
    static const char* compNames[12] = {"_11","_12","_13","_21","_22","_23","_31","_32","_33","_41","_42","_43"};
    // Set each component as a datatype property.
    for (int i = 0; i < 12; ++i) {
        SetDatatypeProperty(matrixInst, GetPropertyByName(model_, compNames[i]), &matrix12[i], 1);
    }
    // Link the matrix instance to the transformation.
    SetObjectProperty(trans, propertyMatrix_, &matrixInst, 1);
    return trans;
}

void TreeGenerator::computeMatrix(double yaw, double pitch,
                                 double tx, double ty, double tz,
                                 double* outMatrix12) {
    // Build a _matrix (row‑major 4×3) using the SDK helpers.
    // The SDK expects the matrix fields _11, _12, ... _43.
    // We first set it to identity, then apply yaw/pitch rotations, and finally set translation.
    _matrix mat;
    // Identity (zero rotation, unit scale).
    _matrix4x3Identity((_matrix4x3*)&mat);
    // Apply yaw (around Y) and pitch (around X). The SDK function takes roll, pitch, yaw.
    // We use roll = 0.
    _matrixRotateByEulerAngles(&mat, 0.0, pitch, yaw);
    // Set translation components.
    mat._41 = tx;
    mat._42 = ty;
    mat._43 = tz;
    // Export to the double array expected by SetDatatypeProperty (row‑major order).
    outMatrix12[0] = mat._11;
    outMatrix12[1] = mat._12;
    outMatrix12[2] = mat._13;
    outMatrix12[3] = mat._21;
    outMatrix12[4] = mat._22;
    outMatrix12[5] = mat._23;
    outMatrix12[6] = mat._31;
    outMatrix12[7] = mat._32;
    outMatrix12[8] = mat._33;
    outMatrix12[9] = mat._41;
    outMatrix12[10] = mat._42;
    outMatrix12[11] = mat._43;
}
