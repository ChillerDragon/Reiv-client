#version 450
#extension GL_ARB_separate_shader_objects : enable

layout (location = 0) in vec2 inVertex;
layout (location = 1) in vec2 inVertexTexCoord;
layout (location = 2) in vec4 inVertexColor;

layout(push_constant) uniform SPosBO {
	layout(offset = 0) mat4x2 gPos;
} gPosBO;

layout (location = 0) noperspective out vec2 texCoord;
layout (location = 1) noperspective out vec4 vertColor;
layout (location = 2) flat out int reivEffect;

void main()
{
	gl_Position = vec4(gPosBO.gPos * vec4(inVertex, 0.0, 1.0), 0.0, 1.0);
	texCoord = inVertexTexCoord;
	// Select the material at a vertex, before multisample rasterization can
	// extrapolate a pixel center outside the covered quad.
	reivEffect = 0;
	if(abs(texCoord.y + 50.0) < 1.0 && texCoord.x > -484.0 && texCoord.x < -412.0)
		reivEffect = 1 + int(floor((texCoord.x + 480.0) * 0.125 + 0.5));
	else if(texCoord.y >= 96.0 && texCoord.y < 97.0 && texCoord.x >= -312.0 && texCoord.x < -307.0)
		reivEffect = 10 + int(floor(texCoord.x + 312.0));
	vertColor = vec4(inVertexColor);
}
