#version 450

layout(location = 0) out vec3 fragColor;

vec2 positions[3] = vec2[](
	vec2( 0.0, -0.65),
	vec2( 0.65,  0.55),
	vec2(-0.65,  0.55)
);

vec3 colors[3] = vec3[](
	vec3(0.96, 0.28, 0.20),
	vec3(0.10, 0.78, 0.63),
	vec3(0.18, 0.45, 0.94)
);

void main() {
	gl_Position = vec4(positions[gl_VertexIndex], 0.0, 1.0);
	fragColor = colors[gl_VertexIndex];
}
