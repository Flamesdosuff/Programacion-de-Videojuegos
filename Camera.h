#ifndef CAMERA_H
#define CAMERA_H

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

class Camera
{
public:
    glm::vec3 Position;
    glm::vec3 Front;
    glm::vec3 Up;
    glm::vec3 Right;
    glm::vec3 WorldUp;

    // Horizontal (XZ-plane) basis vectors completely decoupled from Pitch
    glm::vec3 FlatFront;
    glm::vec3 FlatRight;

    float Yaw;
    float Pitch;

    float MouseSensitivity;
    float Zoom;

    Camera(glm::vec3 position = glm::vec3(0.0f, 0.0f, 0.0f),
           glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f),
           float yaw = -90.0f,
           float pitch = 0.0f)
        : Position(position),
          Front(0.0f, 0.0f, -1.0f),
          Up(0.0f, 1.0f, 0.0f),
          Right(1.0f, 0.0f, 0.0f),
          WorldUp(up),
          FlatFront(0.0f, 0.0f, -1.0f),
          FlatRight(1.0f, 0.0f, 0.0f),
          Yaw(yaw),
          Pitch(pitch),
          MouseSensitivity(0.11f),
          Zoom(60.0f)
    {
        updateCameraVectors();
    }

    glm::mat4 GetViewMatrix() const
    {
        return glm::lookAt(Position, Position + Front, Up);
    }

    // Pure camera look rotation — never alters player position
    void ProcessMouseMovement(float xoffset, float yoffset, bool constrainPitch = true)
    {
        Yaw   += xoffset * MouseSensitivity;
        Pitch += yoffset * MouseSensitivity;

        if (constrainPitch)
        {
            if (Pitch > 85.0f)  Pitch = 85.0f;
            if (Pitch < -85.0f) Pitch = -85.0f;
        }

        updateCameraVectors();
    }

    void ProcessLookRotation(float yawDeltaDeg, float pitchDeltaDeg)
    {
        Yaw   += yawDeltaDeg;
        Pitch += pitchDeltaDeg;
        if (Pitch > 85.0f)  Pitch = 85.0f;
        if (Pitch < -85.0f) Pitch = -85.0f;
        updateCameraVectors();
    }

    void SetAngles(float yawDeg, float pitchDeg)
    {
        Yaw = yawDeg;
        Pitch = pitchDeg;
        if (Pitch > 85.0f)  Pitch = 85.0f;
        if (Pitch < -85.0f) Pitch = -85.0f;
        updateCameraVectors();
    }

    void ProcessMouseScroll(float yoffset)
    {
        Zoom -= yoffset * 2.0f;
        if (Zoom < 35.0f) Zoom = 35.0f;
        if (Zoom > 75.0f) Zoom = 75.0f;
    }

private:
    void updateCameraVectors()
    {
        float yawRad   = glm::radians(Yaw);
        float pitchRad = glm::radians(Pitch);

        glm::vec3 front;
        front.x = std::cos(yawRad) * std::cos(pitchRad);
        front.y = std::sin(pitchRad);
        front.z = std::sin(yawRad) * std::cos(pitchRad);
        Front = glm::normalize(front);

        Right = glm::normalize(glm::cross(Front, WorldUp));
        Up    = glm::normalize(glm::cross(Right, Front));

        glm::vec3 flat(std::cos(yawRad), 0.0f, std::sin(yawRad));
        FlatFront = glm::normalize(flat);
        FlatRight = glm::normalize(glm::cross(FlatFront, WorldUp));
    }
};

#endif
