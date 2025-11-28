#pragma once
#include <algorithm>
#include <array>
#include <glm/glm.hpp>

#include "image.hpp"
#include "vertex.hpp"

void draw_triangle(Image& img, const array<Vertex, 3>& tri) {
  //--------------------------------------------------------
  // 0. CLASSIFY vertices by clip.w (near plane)
  //--------------------------------------------------------
  array<bool, 3> in;
  for (int i = 0; i < 3; i++) in[i] = tri[i].pos.w > 0;  // front of near plane

  int count = in[0] + in[1] + in[2];

  // 0 vertices in front → whole triangle clipped
  if (count == 0) return;

  //--------------------------------------------------------
  // Helper: interpolate along an edge for intersection
  //--------------------------------------------------------
  auto intersect = [&](const Vertex& A, const Vertex& B) {
    double t = A.pos.w / (A.pos.w - B.pos.w);  // solve w(t)=0

    Vertex R;
    R.pos = A.pos + (float)t * (B.pos - A.pos);

    // interpolate color & other attributes
    R.color = A.color + (float)t * (B.color - A.color);

    return R;
  };

  //--------------------------------------------------------
  // Build the clipped polygon (max 4 vertices)
  //--------------------------------------------------------
  vector<Vertex> poly;

  auto push = [&](const Vertex& v) { poly.push_back(v); };

  for (int i = 0; i < 3; i++) {
    int j = (i + 1) % 3;
    const Vertex& A = tri[i];
    const Vertex& B = tri[j];

    bool A_in = in[i];
    bool B_in = in[j];

    if (A_in) push(A);  // keep visible vertex
    if (A_in ^ B_in)    // edge crosses near-plane
      push(intersect(A, B));
  }

  //--------------------------------------------------------
  // Now poly has 1, 2, 3, or 4 vertices.
  // Possible valid clipped shapes:
  //   - 1 vertex: ignore
  //   - 2 vertices: ignore
  //   - 3 vertices: one clipped triangle
  //   - 4 vertices: quad → split into 2 triangles
  //--------------------------------------------------------
  if (poly.size() < 3) return;

  auto rasterize_tri = [&](const Vertex& a, const Vertex& b, const Vertex& c) {
    //--------------------------------------------------------
    // CLIP → NDC → SCREEN mapping
    //--------------------------------------------------------
    auto clip_to_screen = [&](const glm::vec4& p) {
      double x_ndc = p.x / p.w;
      double y_ndc = p.y / p.w;

      double x = (x_ndc * 0.5 + 0.5) * img.width;
      double y = (y_ndc * 0.5 + 0.5) * img.height;

      return glm::dvec2(x, y);
    };

    glm::dvec2 p0 = clip_to_screen(a.pos);
    glm::dvec2 p1 = clip_to_screen(b.pos);
    glm::dvec2 p2 = clip_to_screen(c.pos);

    //--------------------------------------------------------
    // Perspective-correct setup
    //--------------------------------------------------------
    double iz0 = a.pos.z / a.pos.w;
    double iz1 = b.pos.z / b.pos.w;
    double iz2 = c.pos.z / c.pos.w;

    double w0_inv = 1.0 / a.pos.w;
    double w1_inv = 1.0 / b.pos.w;
    double w2_inv = 1.0 / c.pos.w;

    glm::dvec3 ic0 = glm::dvec3(a.color) * w0_inv;
    glm::dvec3 ic1 = glm::dvec3(b.color) * w1_inv;
    glm::dvec3 ic2 = glm::dvec3(c.color) * w2_inv;

    //--------------------------------------------------------
    // Edge function
    //--------------------------------------------------------
    auto edge = [&](glm::dvec2 u, glm::dvec2 v, glm::dvec2 p) {
      return (p.x - u.x) * (v.y - u.y) - (p.y - u.y) * (v.x - u.x);
    };

    double area = edge(p0, p1, p2);
    if (fabs(area) < 1e-12) return;

    //--------------------------------------------------------
    // Bounding box
    //--------------------------------------------------------
    int minX = max(0, (int)floor(min({p0.x, p1.x, p2.x})));
    int maxX = min(img.width - 1, (int)ceil(max({p0.x, p1.x, p2.x})));
    int minY = max(0, (int)floor(min({p0.y, p1.y, p2.y})));
    int maxY = min(img.height - 1, (int)ceil(max({p0.y, p1.y, p2.y})));

    //--------------------------------------------------------
    // Rasterize
    //--------------------------------------------------------
    for (int y = minY; y <= maxY; y++) {
      for (int x = minX; x <= maxX; x++) {
        glm::dvec2 P(x + 0.5, y + 0.5);

        double w0 = edge(p1, p2, P);
        double w1 = edge(p2, p0, P);
        double w2 = edge(p0, p1, P);

        if (!((w0 >= 0 && w1 >= 0 && w2 >= 0) ||
              (w0 <= 0 && w1 <= 0 && w2 <= 0)))
          continue;

        w0 /= area;
        w1 /= area;
        w2 /= area;

        double invW = w0 * w0_inv + w1 * w1_inv + w2 * w2_inv;

        double depth = (w0 * iz0 + w1 * iz1 + w2 * iz2) / invW;

        glm::dvec3 col = (w0 * ic0 + w1 * ic1 + w2 * ic2) / invW;

        img.setColor(x, y, (uint8_t)glm::clamp(col.r, 0.0, 255.0),
                     (uint8_t)glm::clamp(col.g, 0.0, 255.0),
                     (uint8_t)glm::clamp(col.b, 0.0, 255.0), depth);
      }
    }
  };

  //--------------------------------------------------------
  // 6. Rasterize the clipped shape
  //--------------------------------------------------------
  if (poly.size() == 3) {
    rasterize_tri(poly[0], poly[1], poly[2]);
  } else if (poly.size() == 4) {
    // split quad into two triangles
    rasterize_tri(poly[0], poly[1], poly[2]);
    rasterize_tri(poly[0], poly[2], poly[3]);
  }
}
