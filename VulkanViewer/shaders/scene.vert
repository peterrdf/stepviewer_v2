#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;

layout(push_constant) uniform Draw
{
	mat4 mvp;
	vec4 normalMatrix[3]; // object => view space
	uint diffuse;
	uint ambient;
	uint pickID;
	uint flags; // 1: unlit
} draw;

layout(location = 0) out vec3 outNormal;

void main()
{
	gl_Position = draw.mvp * vec4(inPosition, 1.0);
	gl_PointSize = 3.0;
	outNormal = mat3(draw.normalMatrix[0].xyz, draw.normalMatrix[1].xyz, draw.normalMatrix[2].xyz) * inNormal;
}
