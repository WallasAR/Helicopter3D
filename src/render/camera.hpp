#pragma once

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

namespace h3d {

struct Camera {
    glm::vec3 position{0.0f, 6.0f, 12.0f};
    glm::vec3 target{0.0f, 1.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    float fov_deg = 55.0f;
    float near_plane = 0.2f;
    float far_plane = 220.0f;

    glm::mat4 view_matrix() const {
        return glm::lookAt(position, target, up);
    }

    glm::mat4 projection_matrix(float aspect) const {
        return glm::perspective(glm::radians(fov_deg), aspect, near_plane, far_plane);
    }
};

} // namespace h3d
