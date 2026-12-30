#version 450

layout(location = 0) in vec3 inNormal;

layout(push_constant) uniform Draw
{
	mat4 mvp;
	vec4 normalMatrix[3];
	uint diffuse;
	uint ambient;
	uint pickID;
	uint flags;
} draw;

layout(location = 0) out vec4 outColor;
layout(location = 1) out uint outPickID;

void main()
{
	vec4 diffuse = unpackUnorm4x8(draw.diffuse);
	vec3 color = diffuse.rgb;

	if ((draw.flags & 1u) == 0u && dot(inNormal, inNormal) > 0.0) {
		vec3 normal = normalize(inNormal);
		float head = abs(normal.z); // two-sided head light
		float key = abs(dot(normal, normalize(vec3(0.4, 0.6, 0.7))));
		color = unpackUnorm4x8(draw.ambient).rgb * 0.25 + diffuse.rgb * (0.15 + 0.35 * head + 0.4 * key);
	}

	outColor = vec4(color, diffuse.a);
	outPickID = draw.pickID;
}
