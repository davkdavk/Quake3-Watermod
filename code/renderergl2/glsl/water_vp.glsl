#version 460 core
layout(location = 0) in vec4 attr_Position;
layout(location = 5) in vec4 attr_Color;

out vec4 var_WorldPos;
out vec4 var_Color;

void main() {
    var_WorldPos = attr_Position;
    var_Color = attr_Color;
}
