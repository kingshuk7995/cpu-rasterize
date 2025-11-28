#pragma once
#include <glm/glm.hpp>

struct Vertex {
  glm::vec4 pos;  // clip-space input
  glm::vec3 color;
};
