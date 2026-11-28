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

enum GameState {
    STATE_SHOW_SEQUENCE,
    STATE_PLAYER_INPUT,
    STATE_LEVEL_SUCCESS,
    STATE_GAME_OVER,
    STATE_VICTORY
};

GameState currentState = STATE_SHOW_SEQUENCE;

int currentLevel = 1;
int targetSequence[6];
int sequenceLength = 2;
size_t playerIndex = 0;

float sequenceTimer = 0.0f;
float stepDuration = 0.6f;
float feedbackTimer = 0.0f;
int currentStep = 0;
bool isLit = false;

bool key1Pressed = false;
bool key2Pressed = false;
bool key3Pressed = false;
bool key4Pressed = false;

vec3 elementPositions[4] = {
    vec3(-0.5f,  0.5f, 0.0f),
    vec3( 0.5f,  0.5f, 0.0f),
    vec3(-0.5f, -0.5f, 0.0f),
    vec3( 0.5f, -0.5f, 0.0f)
};

void GeneraBuffer();
void UpdateWindow(GLFWwindow* window, Shader shader);
void DrawElement(Shader shader, int index, vec3 customColor, float scaleMultiplier, float rotY);
void ProcessInput(GLFWwindow* window);
void Framebuffer_Size_Callback(GLFWwindow* window, int w, int h);
void GenerateNewSequence();

unsigned int VAO1, VBO1, EBO1;

Camera camera(vec3(0.0f, 0.0f, 3.0f));
float deltaTime = 0.0f;
float lastTime = 0.0f;

int main()
{
    if (!glfwInit()) cout << "Falla al inicializar GLFW" << endl;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(w, h, "Proyecto Parcial 1: Simon Says 3D", NULL, NULL);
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
    glEnable(GL_DEPTH_TEST);

    Shader shader("vertexShader.vs", "fragmentShader.fs");

    GeneraBuffer();
    GenerateNewSequence();

    while (!glfwWindowShouldClose(window))
    {
        float currentFrame = static_cast<float>(glfwGetTime());
        deltaTime = currentFrame - lastTime;
        lastTime = currentFrame;

        ProcessInput(window);

        if (currentState == STATE_SHOW_SEQUENCE)
        {
            sequenceTimer += deltaTime;
            if (sequenceTimer >= stepDuration)
            {
                sequenceTimer = 0.0f;
                isLit = !isLit;
                if (!isLit)
                {
                    currentStep++;
                    if (currentStep >= sequenceLength)
                    {
                        currentState = STATE_PLAYER_INPUT;
                        currentStep = 0;
                        playerIndex = 0;
                        cout << "[TURNO JUGADOR] Reproduce la secuencia." << endl;
                    }
                }
            }
        }
        else if (currentState == STATE_LEVEL_SUCCESS)
        {
            feedbackTimer += deltaTime;
            if (feedbackTimer > 1.0f)
            {
                feedbackTimer = 0.0f;
                currentLevel++;
                if (currentLevel > 5)
                {
                    currentState = STATE_VICTORY;
                    cout << "[VICTORIA] Has superado el Nivel 5. ¡Ganaste!" << endl;
                }
                else
                {
                    GenerateNewSequence();
                }
            }
        }
        else if (currentState == STATE_GAME_OVER)
        {
            feedbackTimer += deltaTime;
            if (feedbackTimer > 1.0f)
            {
                feedbackTimer = 0.0f;
                currentLevel = 1;
                GenerateNewSequence();
                cout << "[REINICIO] Error cometido. Volviendo al Nivel 1." << endl;
            }
        }

        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        shader.use();

        float anguloLuz = currentFrame * 0.8f;
        vec3 lightPos(1.5f * cos(anguloLuz), 0.8f, 1.5f * sin(anguloLuz));
        shader.setVec3("lightPos", lightPos);
        shader.setVec3("lightAmbient", vec3(0.3f, 0.3f, 0.3f));
        shader.setVec3("lightDiffuse", vec3(1.0f, 1.0f, 1.0f));

        for (int i = 0; i < 4; i++)
        {
            vec3 baseColor;
            float scale = 1.0f;
            float rotY = 0.0f;

            if (i == 0) baseColor = vec3(1.0f, 0.0f, 0.0f);
            else if (i == 1) baseColor = vec3(0.0f, 1.0f, 0.0f);
            else if (i == 2) baseColor = vec3(0.0f, 0.0f, 1.0f);
            else if (i == 3) baseColor = vec3(1.0f, 1.0f, 0.0f);

            if (currentState == STATE_SHOW_SEQUENCE)
            {
                if (isLit && targetSequence[currentStep] == i)
                {
                    scale = 1.3f;
                    baseColor = vec3(1.0f, 1.0f, 1.0f);
                }
            }
            else if (currentState == STATE_PLAYER_INPUT)
            {
                if ((i == 0 && glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS) ||
                    (i == 1 && glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS) ||
                    (i == 2 && glfwGetKey(window, GLFW_KEY_3) == GLFW_PRESS) ||
                    (i == 3 && glfwGetKey(window, GLFW_KEY_4) == GLFW_PRESS))
                {
                    scale = 1.2f;
                    baseColor = vec3(1.0f, 1.0f, 1.0f);
                }
            }
            else if (currentState == STATE_LEVEL_SUCCESS)
            {
                baseColor = vec3(0.0f, 1.0f, 0.0f);
                scale = 1.1f;
            }
            else if (currentState == STATE_GAME_OVER)
            {
                baseColor = vec3(1.0f, 0.0f, 0.0f);
            }
            else if (currentState == STATE_VICTORY)
            {
                baseColor = vec3(0.0f, 1.0f, 0.0f);
                scale = 1.0f + 0.2f * sin(currentFrame * 4.0f);
                rotY = currentFrame * 90.0f; 
            }

            DrawElement(shader, i, baseColor, scale, rotY);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteVertexArrays(1, &VAO1);
    glDeleteBuffers(1, &VBO1);
    glDeleteBuffers(1, &EBO1);

    glfwTerminate();
    return 0;
}

void GenerateNewSequence()
{
    sequenceLength = currentLevel + 1;
    for (int i = 0; i < sequenceLength; i++)
    {
        targetSequence[i] = static_cast<int>(glfwGetTime() * 1000.0f) % 4;
    }
    currentState = STATE_SHOW_SEQUENCE;
    currentStep = 0;
    sequenceTimer = 0.0f;
    isLit = false;
    cout << "\n--- NIVEL " << currentLevel << " (Secuencia de " << sequenceLength << " elementos) ---" << endl;
}

void DrawElement(Shader shader, int index, vec3 customColor, float scaleMultiplier, float rotY)
{
    mat4 model = mat4(1.0f);
    model = translate(model, elementPositions[index]);
    model = rotate(model, radians(rotY), vec3(0.0f, 1.0f, 0.0f));
    model = scale(model, vec3(scaleMultiplier * 0.5f));
    shader.setMat4("model", model);

    mat4 view = lookAt(vec3(0.0f, 0.0f, 3.0f), vec3(0.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f));
    mat4 projection = perspective(radians(45.0f), (float)w / (float)h, 0.1f, 100.0f);

    shader.setMat4("view", view);
    shader.setMat4("projection", projection);
    shader.setVec3("ourColorOverride", customColor);

    glBindVertexArray(VAO1);
    glDrawElements(GL_TRIANGLES, 24, GL_UNSIGNED_INT, 0);
}

void ProcessInput(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);

    if (currentState == STATE_PLAYER_INPUT)
    {
        int keyPressed = -1;

        if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS) {
            if (!key1Pressed) { keyPressed = 0; key1Pressed = true; }
        } else { key1Pressed = false; }

        if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS) {
            if (!key2Pressed) { keyPressed = 1; key2Pressed = true; }
        } else { key2Pressed = false; }

        if (glfwGetKey(window, GLFW_KEY_3) == GLFW_PRESS) {
            if (!key3Pressed) { keyPressed = 2; key3Pressed = true; }
        } else { key3Pressed = false; }

        if (glfwGetKey(window, GLFW_KEY_4) == GLFW_PRESS) {
            if (!key4Pressed) { keyPressed = 3; key4Pressed = true; }
        } else { key4Pressed = false; }

        if (keyPressed != -1)
        {
            cout << "Tecla presionada para elemento: " << keyPressed << endl;
            if (targetSequence[playerIndex] == keyPressed)
            {
                playerIndex++;
                if (playerIndex >= static_cast<size_t>(sequenceLength))
                {
                    currentState = STATE_LEVEL_SUCCESS;
                    feedbackTimer = 0.0f;
                    cout << "[ACIERTO] Nivel completado con exito." << endl;
                }
            }
            else
            {
                currentState = STATE_GAME_OVER;
                feedbackTimer = 0.0f;
                cout << "[ERROR] Secuencia incorrecta." << endl;
            }
        }
    }
}

void Framebuffer_Size_Callback(GLFWwindow* window, int w, int h)
{
    glViewport(0, 0, w, h);
}

void GeneraBuffer()
{
    float bipiramidVertices[] = {
         0.0f,  0.5f,  0.0f,                1.0f, 0.5f, 0.0f,
         0.0f, -0.5f,  0.0f,                0.0f, 0.8f, 0.8f,
         0.4f,  0.0f,  0.0f,                1.0f, 0.0f, 0.0f,
         0.0f,  0.0f,  0.4f,                0.0f, 1.0f, 0.0f,
        -0.4f,  0.0f,  0.0f,                0.0f, 0.0f, 1.0f,
         0.0f,  0.0f, -0.4f,                1.0f, 1.0f, 0.0f
    };

    unsigned int bipiramidIndices[] = {
        0, 2, 3,  0, 3, 4,  0, 4, 5,  0, 5, 2,
        1, 3, 2,  1, 4, 3,  1, 5, 4,  1, 2, 5
    };

    glGenVertexArrays(1, &VAO1);
    glGenBuffers(1, &VBO1);
    glGenBuffers(1, &EBO1);

    glBindVertexArray(VAO1);
    glBindBuffer(GL_ARRAY_BUFFER, VBO1);
    glBufferData(GL_ARRAY_BUFFER, sizeof(bipiramidVertices), bipiramidVertices, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO1);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(bipiramidIndices), bipiramidIndices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}