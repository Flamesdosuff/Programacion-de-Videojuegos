#include "glad/glad.h"
#include "GLFW/glfw3.h"
#include "Shader.h"
#include "Camera.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <iostream>

using namespace std;
using namespace glm;

const unsigned int w = 800;
const unsigned int h = 600;

void GeneraBuffer();
void UpdateWindow(GLFWwindow* window, Shader shader);
void SistemaCoordenado(Shader shader, float xOffset, float yOffset, float rotY);
void ProcessInput(GLFWwindow* window);
void Framebuffer_Size_Callback(GLFWwindow* window, int w, int h);
void Mouse_callback(GLFWwindow* window, double xposIn, double yposIn);
void Scroll_callback(GLFWwindow* window, double xoffset, double yoffset);

unsigned int VAO1, VBO1, EBO1;
unsigned int VAO2, VBO2, EBO2;

float moveX = 0.0f, moveY = 0.0f;
float rotationAngle = 0.0f;
float scaleFactor = 1.0f;

bool keyCPressed = false; 

bool restrictedCameraMode = false; 
float restrictedX = 0.0f;
float restrictedY = 0.0f;
const float limiteX = 1.5f;        
const float limiteY = 1.2f;        

Camera camera(vec3(0.0f, 0.0f, 3.0f));
float lastX = w / 2.0f;
float lastY = h / 2.0f;
bool firstMouse = true;

float deltaTime = 0.0f;
float lastTime = 0.0f;

int main()
{
    if (!glfwInit()) cout << "Falla al inicializar GLFW" << endl;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(w, h, "P2_A2: Camara Dual", NULL, NULL);
    if (window == NULL)
    {
        cout << "Falla al crear ventana" << endl;
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
    {
        cout << "Falla al utilizar GLAD" << endl;
        return -1;
    }

    glfwSetFramebufferSizeCallback(window, Framebuffer_Size_Callback);
    glfwSetCursorPosCallback(window, Mouse_callback);
    glfwSetScrollCallback(window, Scroll_callback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    glEnable(GL_DEPTH_TEST);

    Shader shader("../vertexShader.vs", "../fragmentShader.fs");

    GeneraBuffer();
    UpdateWindow(window, shader);

    glDeleteVertexArrays(1, &VAO1);
    glDeleteBuffers(1, &VBO1);
    glDeleteBuffers(1, &EBO1);
    glDeleteVertexArrays(1, &VAO2);
    glDeleteBuffers(1, &VBO2);
    glDeleteBuffers(1, &EBO2);

    glfwTerminate();
    return 0;
}

void Framebuffer_Size_Callback(GLFWwindow* window, int w, int h)
{
    glViewport(0, 0, w, h);
}

void GeneraBuffer()
{
    float cubeVertices[] = {
        -0.3f, -0.3f, -0.3f,  1.0f, 0.0f, 0.0f,
         0.3f, -0.3f, -0.3f,  0.0f, 1.0f, 0.0f,
         0.3f,  0.3f, -0.3f,  0.0f, 0.0f, 1.0f,
        -0.3f,  0.3f, -0.3f,  1.0f, 1.0f, 0.0f,
        -0.3f, -0.3f,  0.3f,  1.0f, 0.0f, 1.0f,
         0.3f, -0.3f,  0.3f,  0.0f, 1.0f, 1.0f,
         0.3f,  0.3f,  0.3f,  0.5f, 0.5f, 0.5f,
        -0.3f,  0.3f,  0.3f,  1.0f, 0.5f, 0.0f
    };

    unsigned int cubeIndices[] = {
        0, 1, 2,  2, 3, 0,
        4, 5, 6,  6, 7, 4,
        0, 4, 7,  7, 3, 0,
        1, 5, 6,  6, 2, 1,
        3, 2, 6,  6, 7, 3,
        0, 1, 5,  5, 4, 0
    };

    glGenVertexArrays(1, &VAO1);
    glGenBuffers(1, &VBO1);
    glGenBuffers(1, &EBO1);

    glBindVertexArray(VAO1);
    glBindBuffer(GL_ARRAY_BUFFER, VBO1);
    glBufferData(GL_ARRAY_BUFFER, sizeof(cubeVertices), cubeVertices, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO1);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(cubeIndices), cubeIndices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    float pyramidVertices[] = {
         0.0f,  0.5f,  0.0f,  1.0f, 1.0f, 1.0f,
        -0.3f, -0.5f,  0.3f,  1.0f, 0.0f, 0.0f,
         0.3f, -0.5f,  0.3f,  0.0f, 1.0f, 0.0f,
         0.3f, -0.5f, -0.3f,  0.0f, 0.0f, 1.0f,
        -0.3f, -0.5f, -0.3f,  1.0f, 1.0f, 0.0f
    };

    unsigned int pyramidIndices[] = {
        0, 1, 2,
        0, 2, 3,
        0, 3, 4,
        0, 4, 1,
        1, 4, 3,  1, 3, 2
    };

    glGenVertexArrays(1, &VAO2);
    glGenBuffers(1, &VBO2);
    glGenBuffers(1, &EBO2);

    glBindVertexArray(VAO2);
    glBindBuffer(GL_ARRAY_BUFFER, VBO2);
    glBufferData(GL_ARRAY_BUFFER, sizeof(pyramidVertices), pyramidVertices, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO2);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(pyramidIndices), pyramidIndices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}

void SistemaCoordenado(Shader shader, float xOffset, float yOffset, float rotY)
{
    mat4 model = mat4(1.0f);
    model = translate(model, vec3(xOffset + moveX, yOffset + moveY, 0.0f));
    model = rotate(model, radians(20.0f), vec3(1.0f, 1.0f, 0.0f));
    model = rotate(model, radians(rotY + rotationAngle), vec3(0.0f, 1.0f, 0.0f));
    model = scale(model, vec3(scaleFactor, scaleFactor, scaleFactor));
    shader.setMat4("model", model);

    mat4 view;
    mat4 projection;

    if (restrictedCameraMode)
    {
        view = lookAt(
            vec3(restrictedX, restrictedY, 3.0f),
            vec3(restrictedX, restrictedY, 0.0f),
            vec3(0.0f, 1.0f, 0.0f)
        );
        projection = perspective(radians(45.0f), (float)w / (float)h, 0.1f, 100.0f);
    }
    else
    {
        view = camera.GetViewMatrix();
        projection = perspective(radians(camera.Zoom), (float)w / (float)h, 0.1f, 100.0f);
    }

    shader.setMat4("view", view);
    shader.setMat4("projection", projection);
}

void UpdateWindow(GLFWwindow* window, Shader shader)
{
    while (!glfwWindowShouldClose(window))
    {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastTime;
        lastTime = currentFrame;

        ProcessInput(window);

        glClearColor(0.05f, 0.05f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        shader.use();

        shader.setVec3("dirLight.direction", vec3(-0.2f, -1.0f, -0.3f));
        shader.setVec3("dirLight.ambient", vec3(0.3f, 0.3f, 0.3f));
        shader.setVec3("dirLight.diffuse", vec3(0.8f, 0.8f, 0.8f));

        shader.setVec3("pointLights[0].position", vec3(-2.0f, 0.0f, 1.0f));
        shader.setVec3("pointLights[0].ambient", vec3(0.3f, 0.0f, 0.3f));
        shader.setVec3("pointLights[0].diffuse", vec3(2.5f, 0.0f, 2.5f));
        shader.setFloat("pointLights[0].constant", 1.0f);
        shader.setFloat("pointLights[0].linear", 0.02f);
        shader.setFloat("pointLights[0].quadratic", 0.002f);

        shader.setVec3("pointLights[1].position", vec3(2.0f, 0.0f, 1.0f));
        shader.setVec3("pointLights[1].ambient", vec3(0.0f, 0.3f, 0.3f));
        shader.setVec3("pointLights[1].diffuse", vec3(0.0f, 2.5f, 2.5f));
        shader.setFloat("pointLights[1].constant", 1.0f);
        shader.setFloat("pointLights[1].linear", 0.02f);
        shader.setFloat("pointLights[1].quadratic", 0.002f);

        shader.setVec3("spotLights[0].position", vec3(-0.55f, 2.0f, 0.0f));
        shader.setVec3("spotLights[0].direction", vec3(0.0f, -1.0f, 0.0f));
        shader.setVec3("spotLights[0].ambient", vec3(0.0f, 0.4f, 0.0f));
        shader.setVec3("spotLights[0].diffuse", vec3(0.0f, 3.0f, 0.0f));
        shader.setFloat("spotLights[0].cutOff", cos(radians(35.0f)));
        shader.setFloat("spotLights[0].outerCutOff", cos(radians(45.0f)));
        shader.setFloat("spotLights[0].constant", 1.0f);
        shader.setFloat("spotLights[0].linear", 0.02f);
        shader.setFloat("spotLights[0].quadratic", 0.002f);

        shader.setVec3("spotLights[1].position", vec3(0.55f, 2.0f, 0.0f));
        shader.setVec3("spotLights[1].direction", vec3(0.0f, -1.0f, 0.0f));
        shader.setVec3("spotLights[1].ambient", vec3(0.4f, 0.2f, 0.0f));
        shader.setVec3("spotLights[1].diffuse", vec3(3.0f, 1.5f, 0.0f));
        shader.setFloat("spotLights[1].cutOff", cos(radians(35.0f)));
        shader.setFloat("spotLights[1].outerCutOff", cos(radians(45.0f)));
        shader.setFloat("spotLights[1].constant", 1.0f);
        shader.setFloat("spotLights[1].linear", 0.02f);
        shader.setFloat("spotLights[1].quadratic", 0.002f);

        SistemaCoordenado(shader, -0.55f, 0.0f, 0.0f);
        glBindVertexArray(VAO1);
        glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0);

        SistemaCoordenado(shader, 0.55f, 0.0f, -25.0f);
        glBindVertexArray(VAO2);
        glDrawElements(GL_TRIANGLES, 18, GL_UNSIGNED_INT, 0);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }
}

void ProcessInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    if (glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS)
    {
        if (!keyCPressed)
        {
            restrictedCameraMode = !restrictedCameraMode;
            keyCPressed = true;
        }
    }
    else {
        keyCPressed = false;
    }

    if (restrictedCameraMode)
    {
        float speed = 0.02f;
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS)
            restrictedY += speed;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS)
            restrictedY -= speed;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS)
            restrictedX -= speed;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS)
            restrictedX += speed;

        if (restrictedX > limiteX)  restrictedX = limiteX;
        if (restrictedX < -limiteX) restrictedX = -limiteX;
        if (restrictedY > limiteY)  restrictedY = limiteY;
        if (restrictedY < -limiteY) restrictedY = -limiteY;
    }
    else
    {
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS)
            camera.ProcessKeyboard(FORWARD, deltaTime);
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS)
            camera.ProcessKeyboard(BACKWARD, deltaTime);
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS)
            camera.ProcessKeyboard(LEFT, deltaTime);
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS)
            camera.ProcessKeyboard(RIGHT, deltaTime);
    }

    if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

void Mouse_callback(GLFWwindow* window, double xposIn, double yposIn)
{
    if (restrictedCameraMode) return;

    float xpos = static_cast<float>(xposIn);
    float ypos = static_cast<float>(yposIn);

    if (firstMouse)
    {
        lastX = xpos;
        lastY = ypos;
        firstMouse = false;
    }

    float xoffset = xpos - lastX;
    float yoffset = lastY - ypos; 
    lastX = xpos;
    lastY = ypos;

    camera.ProcessMouseMovement(xoffset, yoffset);
}

void Scroll_callback(GLFWwindow* window, double xoffset, double yoffset)
{
    if (restrictedCameraMode) return;
    camera.ProcessMouseScroll(static_cast<float>(yoffset));
}