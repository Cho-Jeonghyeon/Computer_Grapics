#define NOMINMAX
#include <Windows.h>
#include <gl/glew.h>
#include <gl/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <cmath>

#define WIDTH 1920
#define HEIGHT 1080

using namespace std;

GLuint shaderProgramID = 0;
GLuint vao = 0, vbo[2] = {};
int screenWidth = WIDTH, screenHeight = HEIGHT;

void InputProcess(GLFWwindow* window);
void DrawScene();
void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
void UpdateAnimation(float deltaTime);

//--- 입력은 상태만 바꾸고, DrawScene은 이 상태를 읽어서 그리도록 나눈다.
//--- 처음에는 좌표축만 보이고 C 또는 P를 눌러 도형을 선택한다.
int objectType = 0; // 0: 선택 전, 1: 육면체, 2: 사각뿔
bool depthTest = true;
bool wireframe = false;
glm::vec3 objectPosition(0.0f);  
float angleX = 30.0f, angleY = 30.0f;
int rotateX = 0, rotateY = 0; // 0: 정지, 1: 양의 방향, -1: 음의 방향
float deltaTime = 0.0f;


//--- 셰이더 파일 읽기, 컴파일, 프로그램 연결
string filetobuf(const char* name)
{
    wchar_t exePath[32768];
    DWORD length = GetModuleFileNameW(nullptr, exePath, 32768);
    ifstream file;
    if (length > 0 && length < 32768)
        file.open(filesystem::path(exePath).parent_path() / name);
    if (!file.is_open()) {
        file.clear();
        file.open(name);
    }
    if (!file) {
        cerr << "Cannot open shader: " << name << endl;
        return "";
    }
    ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

GLuint MakeShader(const char* name, GLenum type)

{
    string sourceText = filetobuf(name);
    if (sourceText.empty()) return 0;
    const char* source = sourceText.c_str();
    GLuint shader = glCreateShader(type);

    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint result;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &result);
    if (!result) {
        char log[2048];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        cerr << name << ": " << log << endl;
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

bool InitShader()
{
    GLuint vertexShader = MakeShader("vertex.glsl", GL_VERTEX_SHADER);
    GLuint fragmentShader = MakeShader("fragment.glsl", GL_FRAGMENT_SHADER);
    if (!vertexShader || !fragmentShader) {
        if (vertexShader) glDeleteShader(vertexShader);
        if (fragmentShader) glDeleteShader(fragmentShader);
        return false;
    }
    shaderProgramID = glCreateProgram();
    glAttachShader(shaderProgramID, vertexShader);
    glAttachShader(shaderProgramID, fragmentShader);

    glLinkProgram(shaderProgramID);

    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    GLint result;
    glGetProgramiv(shaderProgramID, GL_LINK_STATUS, &result);
    if (!result) {
        char log[2048];
        glGetProgramInfoLog(shaderProgramID, sizeof(log), nullptr, log);
        cerr << "Shader link failed: " << log << endl;
    }
    return result == GL_TRUE;
}

//--- 육면체 36개, 사각뿔 18개, 좌표축 6개 순서로 정점을 저장한다.
void InitBuffer()
{
    const GLfloat positions[][3] = {
        //--- 앞면
        {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f},
        {-0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
        //--- 뒷면
        { 0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f},
        { 0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f},
        //--- 왼쪽 면
        {-0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f,-0.5f},
        //--- 오른쪽 면
        { 0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f},
        { 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f, 0.5f},
        //--- 윗면
        {-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f},
        {-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f},
        //--- 아랫면
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f},
        //--- 사각뿔은 바닥 모서리 두 점과 꼭대기를 연결해서 옆면을 만든다.
        {-0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}, {0.0f,0.5f,0.0f},
        { 0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}, {0.0f,0.5f,0.0f},
        {-0.5f,-0.5f,-0.5f}, {-0.5f,-0.5f, 0.5f}, {0.0f,0.5f,0.0f},
        { 0.5f,-0.5f, 0.5f}, { 0.5f,-0.5f,-0.5f}, {0.0f,0.5f,0.0f},
        //--- 사각뿔 바닥은 사각형이므로 삼각형 두 개가 필요하다.
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f},
        {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f},
        //--- 원점을 지나는 x, y, z축을 -1부터 1까지 그린다.
        {-1.0f,0.0f,0.0f}, {1.0f,0.0f,0.0f},
        {0.0f,-1.0f,0.0f}, {0.0f,1.0f,0.0f},
        {0.0f,0.0f,-1.0f}, {0.0f,0.0f,1.0f}
    };
    GLfloat colors[60][3];
    //--- 이번에는 면 색상이 아니라 꼭짓점 색상이다.
    //--- 좌표 -0.5~0.5를 색상 0~1로 바꾸면 육면체의 8개 꼭짓점 색이 모두 달라진다.
    //--- 같은 꼭짓점이 여러 삼각형에 들어가도 좌표가 같으니 색도 같아진다.
    //--- 사각뿔도 바닥 네 꼭짓점과 꼭대기가 서로 다른 색을 갖는다.
    for (int i = 0; i < 54; ++i)
        for (int j = 0; j < 3; ++j)
            colors[i][j] = positions[i][j] + 0.5f;
    //--- 좌표축은 도형과 구분되도록 x 빨강, y 초록, z 파랑으로 고정한다.
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 3; ++j)
            colors[54 + i][j] = (i / 2 == j) ? 1.0f : 0.0f;

    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(2, vbo);

    //--- 위치와 색상을 각각의 VBO에 저장한다.
    glBindBuffer(GL_ARRAY_BUFFER, vbo[0]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(positions), positions, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);

    glBindBuffer(GL_ARRAY_BUFFER, vbo[1]);
    glBufferData(GL_ARRAY_BUFFER, sizeof(colors), colors, GL_STATIC_DRAW);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(1);
}

void DrawScene()
{
    if (screenWidth <= 0 || screenHeight <= 0) return;
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(shaderProgramID);

    //--- 뷰포트를 정사각형으로 유지하면 창을 늘려도 도형이 찌그러지지 않는다.
    int side = min(screenWidth, screenHeight);
    glViewport((screenWidth - side) / 2, (screenHeight - side) / 2, side, side);
    glm::mat4 view(1.0f);
    glm::mat4 projection = glm::ortho(-1.0f, 1.0f, -1.0f, 1.0f, -3.0f, 3.0f);
    GLint modelLoc = glGetUniformLocation(shaderProgramID, "model");
    GLint viewLoc = glGetUniformLocation(shaderProgramID, "view");
    GLint projLoc = glGetUniformLocation(shaderProgramID, "projection");
    glUniformMatrix4fv(viewLoc, 1, GL_FALSE, &view[0][0]);
    glUniformMatrix4fv(projLoc, 1, GL_FALSE, &projection[0][0]);
    glBindVertexArray(vao);

    if (depthTest) glEnable(GL_DEPTH_TEST);
    else glDisable(GL_DEPTH_TEST);

    //--- 좌표축까지 도형의 행렬로 그리면 같이 이동하고 회전해 버린다.
    //--- 축에는 항상 같은 행렬을 보내서 화면 중앙에 고정한다.
    glm::mat4 axisModel(1.0f);
    axisModel = glm::rotate(axisModel, glm::radians(30.0f), glm::vec3(1, 0, 0));
    axisModel = glm::rotate(axisModel, glm::radians(30.0f), glm::vec3(0, 1, 0));
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &axisModel[0][0]);
    glDrawArrays(GL_LINES, 54, 6);

    //--- 먼저 자기 중심에서 회전한 뒤 이동해야 원점 주위를 공전하지 않는다.
    //--- T * Rx * Ry는 정점에 오른쪽부터 적용된다.
    glm::mat4 model = glm::translate(glm::mat4(1.0f), objectPosition);
    model = glm::rotate(model, glm::radians(angleX), glm::vec3(1, 0, 0));
    model = glm::rotate(model, glm::radians(angleY), glm::vec3(0, 1, 0));
    glUniformMatrix4fv(modelLoc, 1, GL_FALSE, &model[0][0]);
    glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);
    if (objectType == 1) glDrawArrays(GL_TRIANGLES, 0, 36);
    else if (objectType == 2) glDrawArrays(GL_TRIANGLES, 36, 18);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

//--- 한 번 누를 때 한 번 바뀌는 명령은 콜백으로 처리한다.
void KeyCallback(GLFWwindow*, int key, int, int action, int mods)
{
    if (action != GLFW_PRESS) return;
    //--- GLFW 키 코드는 대소문자가 같아서 Shift 상태도 함께 확인해야 한다.
    bool upper = (mods & GLFW_MOD_SHIFT) != 0;
    switch (key) {
    case GLFW_KEY_C: objectType = 1; break;
    case GLFW_KEY_P: objectType = 2; break;
    case GLFW_KEY_H: depthTest = !depthTest; break;
    case GLFW_KEY_W: wireframe = !upper; break; // w: 선, Shift+W: 면
    case GLFW_KEY_X: rotateX = upper ? -1 : 1; break;
    case GLFW_KEY_Y: rotateY = upper ? -1 : 1; break;
    case GLFW_KEY_S:
        //--- 위치만 돌려놓으면 다음 프레임에 또 회전하므로 방향 상태도 지운다.
        objectPosition = glm::vec3(0.0f);
        angleX = angleY = 30.0f;
        rotateX = rotateY = 0;
        break;
    }
}

void InputProcess(GLFWwindow* window)
{
    if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS)
        glfwSetWindowShouldClose(window, true);
    if (objectType == 0) return;
    //--- 방향키는 누르는 동안 계속 움직여야 하므로 매 프레임 폴링한다.
    //--- 초당 이동량에 경과 시간을 곱하면 컴퓨터 속도에 덜 영향을 받는다.
    float distance = 0.6f * deltaTime;
    if (glfwGetKey(window, GLFW_KEY_LEFT) == GLFW_PRESS) objectPosition.x -= distance;
    if (glfwGetKey(window, GLFW_KEY_RIGHT) == GLFW_PRESS) objectPosition.x += distance;
    if (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS) objectPosition.y += distance;
    if (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS) objectPosition.y -= distance;
}

void UpdateAnimation(float dt)
{
    if (objectType == 0) return;
    //--- 키를 놓아도 방향을 기억하고 있으므로 회전 애니메이션은 계속된다.
    //--- 각도가 끝없이 커지지 않도록 한 바퀴를 넘으면 정리한다.
    angleX = fmod(angleX + rotateX * 60.0f * dt, 360.0f);
    angleY = fmod(angleY + rotateY * 60.0f * dt, 360.0f);
}

int main()
{
    //--- GLFW, OpenGL 컨텍스트, GLEW 초기화
    if (!glfwInit()) return -1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* window = glfwCreateWindow(WIDTH, HEIGHT, "work_14 - Vertex Colors and Transform", nullptr, nullptr);
    if (!window) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) {
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    if (!InitShader()) {
        if (shaderProgramID) glDeleteProgram(shaderProgramID);
        glfwDestroyWindow(window); glfwTerminate(); return -1;
    }
    InitBuffer();
    glEnable(GL_DEPTH_TEST);
    glfwSwapInterval(1);
    glfwSetKeyCallback(window, KeyCallback);
    cout << "C: cube | P: pyramid | H: depth test on/off\n"
         << "W: wireframe | Shift+W: solid\n"
         << "X/Y: positive rotation | Shift+X/Y: negative rotation\n"
         << "Arrows: move | S: reset position/rotation and stop | Esc: exit\n";

    //--- 창 크기가 바뀌면 뷰포트와 투영에 사용할 크기를 갱신한다.
    glfwSetFramebufferSizeCallback(window, [](GLFWwindow*, int width, int height) {
        screenWidth = width;
        screenHeight = height;
        glViewport(0, 0, width, height);
    });
    glfwGetFramebufferSize(window, &screenWidth, &screenHeight);
    glViewport(0, 0, screenWidth, screenHeight);

    //--- 메인 루프
    double previousTime = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        double currentTime = glfwGetTime();
        //--- 창을 끌거나 중단했다 돌아왔을 때 한 번에 멀리 움직이지 않도록 제한한다.
        deltaTime = min(float(currentTime - previousTime), 0.05f);
        previousTime = currentTime;
        glfwPollEvents();
        InputProcess(window);
        UpdateAnimation(deltaTime);
        DrawScene();
        glfwSwapBuffers(window);
    }
    glDeleteBuffers(2, vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(shaderProgramID);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}


// ============================================================================
// [실습 14 오픈북 참고 노트] 실행 흐름 / 입력 / 변환 / GLSL 연결
// 검색어: [흐름] [상태] [콜백] [이동] [시간] [버퍼] [색] [뷰포트]
//         [직교투영] [DrawScene] [행렬] [GLSL] [깊이] [수정위치] [추적]
// 아래 내용은 설명용 주석이며 실행되는 코드는 아니다.
// ============================================================================
//
// [흐름] 1. 프로그램 전체 실행 순서
// 처음 한 번:
//   glfwInit -> 창/컨텍스트 생성 -> glfwMakeContextCurrent -> glewInit
//   -> InitShader -> InitBuffer -> 깊이 검사 설정 -> 콜백 등록 -> 뷰포트 초기화
// 매 프레임:
//   시간 계산 -> glfwPollEvents -> InputProcess -> UpdateAnimation
//   -> DrawScene -> glfwSwapBuffers
// 종료: VBO/VAO/셰이더 프로그램 삭제 -> 창 삭제 -> glfwTerminate.
//
// 기존 기본 큐브와 같은 부분:
//   filetobuf: GLSL 파일을 exe 폴더에서 먼저 찾고, 실패하면 작업 디렉터리에서 찾음.
//   MakeShader: 파일 읽기 -> glShaderSource -> glCompileShader -> 성공 검사.
//   InitShader: 두 셰이더 컴파일 -> 프로그램 생성/부착 -> 링크 -> 성공 검사.
//   컴파일/링크는 준비 단계, glUseProgram은 사용할 프로그램 선택,
//   glDrawArrays는 실제 그리기 명령이다. 서로 같은 일이 아니다.
//
// 이번 실습의 핵심:
//   입력은 상태를 바꿈 -> 애니메이션은 상태를 시간에 따라 갱신
//   -> DrawScene은 현재 상태로 행렬과 OpenGL 설정을 만들어 그림.
//   회전/이동한다고 매 프레임 positions 배열이나 VBO를 다시 만들지 않는다.
//
// [상태] 2. 전역변수와 담당 함수
// objectType: 0=선택 전, 1=큐브, 2=사각뿔. KeyCallback이 변경, DrawScene이 사용.
// depthTest: 깊이 검사 여부. KeyCallback이 반전, DrawScene이 실제 GL 설정 적용.
// wireframe: true=선, false=면. KeyCallback이 변경, DrawScene이 적용.
// objectPosition: 도형의 이동량. InputProcess가 변경, DrawScene이 translate에 사용.
// angleX/Y: 현재 회전각(도 단위). 초기값 30도. UpdateAnimation이 갱신.
// rotateX/Y: 회전 방향(0=정지, +1=증가, -1=감소). KeyCallback이 변경.
// deltaTime: 이번 갱신에 반영할 시간(초). 메인 루프가 계산.
// 각도 30, 방향 0이면 '30도 돌아간 자세로 정지'. 각도와 회전 속도/방향은 별개.
// 시작 시 objectType=0이므로 축만 보인다. C/P를 눌러야 도형이 나온다.
//
// [콜백] 3. API 함수와 사용자 정의 함수 구분
// glfwSetKeyCallback, glfwPollEvents, glfwGetKey: GLFW가 제공하는 API.
// KeyCallback, InputProcess, UpdateAnimation, DrawScene: 우리가 작성한 함수.
// glm::translate/rotate/ortho: GLM 수학 함수. 행렬을 계산할 뿐 직접 그리지 않음.
// glUniformMatrix4fv/glDrawArrays/glViewport: OpenGL API.
//
// glfwSetKeyCallback(window, KeyCallback): 함수 주소를 등록하는 일. 처음 한 번.
// KeyCallback 뒤에 ()가 없으므로 그 자리에서 호출하는 것이 아니다.
// glfwPollEvents(): 매 프레임 호출해 이벤트를 처리. 이벤트가 없어도 기다리지 않음.
//   처리 중 필요한 콜백을 호출하고 GLFW의 내부 입력 상태를 갱신한다.
//   운영체제/GLFW가 이벤트 전달과 대기를 관리하며 우리가 큐를 구현할 필요는 없다.
// InputProcess(window): 우리가 매 프레임 직접 호출. 안에서 키 상태를 조회한다.
// glfwGetKey는 매번 하드웨어를 직접 검사하는 것이 아니라 GLFW의 저장된 상태 조회.
//
// 키 콜백의 정해진 형식:
//   void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
// GLFW가 이벤트를 처리할 때 위 다섯 인수를 채워서 등록된 함수를 호출한다.
//   window=어느 창, key=어떤 키, scancode=플랫폼 키 코드,
//   action=PRESS/RELEASE/REPEAT, mods=Shift/Ctrl 등 보조키 비트 정보.
// 현재 정의의 GLFWwindow*와 세 번째 int는 안 쓰므로 이름만 생략한 것이다.
// 인수를 안 받는다는 뜻이 아니다. 세 인수 함수로 바꾸면 콜백 타입이 맞지 않는다.
//
// if (action != GLFW_PRESS) return;
//   최초 눌림만 처리. 키를 떼는 RELEASE와 자동 반복 REPEAT는 무시한다.
// bool upper = (mods & GLFW_MOD_SHIFT) != 0;
//   비트 AND로 Shift 상태 확인. Caps Lock이나 문자 자체의 대소문자 검사가 아니다.
//
// C: 큐브, P: 사각뿔. 이미 저장된 데이터 중 그릴 범위만 선택한다.
// H: depthTest = !depthTest. 누를 때마다 켜기/끄기 반전.
// W: 선 표시, Shift+W: 면 표시. W는 토글이 아니라 모드 지정이다.
// X/Y: 해당 회전 방향 +1, Shift+X/Y: -1. 누른 순간 각도를 직접 바꾸지 않는다.
// S: 위치=(0,0,0), 각도=(30,30), 회전 방향=(0,0).
//   방향을 0으로 안 만들면 각도를 초기화해도 다음 프레임에 다시 회전한다.
//   S는 도형 종류, wireframe, depthTest는 초기화하지 않는다.
//
// [이동] 4. InputProcess: 누르는 동안 계속 이동
// ESC는 종료 플래그 설정. objectType==0이면 그 뒤 이동 처리는 하지 않는다.
// distance = 0.6f * deltaTime;   // 초당 0.6 좌표 단위 이동
// LEFT/RIGHT: objectPosition.x 감소/증가. UP/DOWN: y 증가/감소.
// 현재 view가 단위행렬이므로 XY 이동은 화면 좌우/상하에 대응한다.
// 키를 놓으면 더 이상 이동하지 않는다. 화면 밖 이동을 막는 제한은 없다.
// 독립된 if이므로 두 방향키를 동시에 적용할 수 있다.
// 대각선 정규화는 없어 두 축 이동 시 전체 속력은 한 축보다 sqrt(2)배 커진다.
// 반대 방향 두 키는 동일한 이동량이 더해졌다 빠져 서로 상쇄된다.
//
// [시간] 5. deltaTime과 회전 애니메이션
// currentTime - previousTime: 이전 측정부터 흐른 초 단위 시간.
// previousTime = currentTime: 다음 반복에서 차이를 구할 기준 갱신.
// deltaTime = min(실제경과시간, 0.05f): 최대 0.05초만 이번 갱신에 반영.
//   긴 멈춤 뒤 갑자기 멀리 움직이는 것을 줄이지만 실제 시간과는 차이가 생긴다.
//   실제 1초여도 0.05초만 반영하며 나머지 0.95초를 나중에 따라잡지 않는다.
//   지속적으로 20 FPS 미만이면 잘리는 시간 때문에 실제 시간보다 느리게 움직인다.
//   deltaTime이 특별해서 오차가 사라지는 것이 아니라 의도적인 시간 제한이다.
//
// UpdateAnimation(dt):
//   angleX = fmod(angleX + rotateX * 60.0f * dt, 360.0f);
//   angleY도 동일. 초당 60도 * 방향 * 시간만큼 각도 갱신.
//   60 FPS에서 dt 약 1/60이면 +방향은 프레임당 약 1도 증가.
//   X를 놓아도 rotateX=1이 저장되어 있으므로 계속 회전한다.
//   X/Y를 모두 시작하면 두 각도가 함께 갱신된다.
// fmod(370,360)=10. 큰 각도를 정리. 음수 결과도 가능(-10은 -10), 회전에 문제없음.
// 도형 선택 전에는 UpdateAnimation도 반환하여 각도는 갱신하지 않는다.
//
// [버퍼] 6. 도형 데이터와 VAO/VBO
// positions의 정점 항목 범위:
//   0~35: 큐브 36개 = 6면 * 면당 2삼각형 * 삼각형당 3정점.
//   36~53: 사각뿔 18개 = 옆면 4삼각형 + 바닥 2삼각형.
//   54~59: 좌표축 6개 = 축 3개 * 선당 2정점.
// 큐브의 기하학적 꼭짓점은 8개지만 여기서는 삼각형마다 정점 항목을 반복한다.
// 하나의 VBO에 여러 도형을 저장하고 glDrawArrays의 시작점/개수로 구분한다.
// vbo[0]=위치 데이터, vbo[1]=색 데이터. vao=각 속성의 읽기 설정 묶음.
// GLuint 변수에는 데이터 자체가 아니라 OpenGL 객체를 식별하는 번호가 들어 있다.
// glBindBuffer: 현재 작업할 버퍼 선택. glBufferData: 저장 공간 준비 및 원본 복사.
// GL_STATIC_DRAW: 거의 안 바꾸는 데이터를 그리기에 쓴다는 힌트. 이동 금지 아님.
// 지역 배열은 InitBuffer 종료 후 사라져도 복사된 VBO 데이터는 유지된다.
//
// glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr):
//   0=속성 번호, 3=성분 수, GL_FLOAT=성분 타입,
//   GL_FALSE=정수 정규화 요청 없음(현재 float 자료에는 영향 없음),
//   stride 0=빈틈없이 연결된 자료, nullptr=버퍼 안의 시작 오프셋 0바이트.
// 이 호출 당시 연결된 VBO와 읽기 형식이 현재 VAO 속성 설정에 기록된다.
// glEnableVertexAttribArray(0/1): 그 속성을 배열에서 읽도록 활성화.
// location 0 -> vertex.glsl의 vPosition, location 1 -> vColor.
//
// [색] 7. 정점 색과 보간
// colors[i][j] = positions[i][j] + 0.5f;  // 처음 54개 정점에 적용
//   (x,y,z)를 (R,G,B)에 대응. -0.5~0.5를 0~1로 변환하는 이 코드만의 규칙.
//   (-.5,-.5,-.5) -> 검정, (.5,-.5,-.5) -> 빨강, (.5,.5,.5) -> 흰색.
//   사각뿔 꼭대기 (0,.5,0) -> (.5,1,.5).
// 같은 위치의 중복 정점은 같은 색. 초기화 때 계산하므로 이동해도 색이 붙어 다님.
// 축: colors[54+i][j] = (i/2==j) ? 1 : 0;
//   i=0,1은 X축 빨강; 2,3은 Y축 초록; 4,5는 Z축 파랑.
// 각 삼각형 내부는 정점 색을 보간하여 그라데이션이 생긴다. 조명 계산은 없다.
//
// [뷰포트] 8. 창 / 뷰포트 / 지우기 구분
// glfwCreateWindow: 실제 창 생성. glfwGetFramebufferSize: 실제 렌더링 픽셀 크기 조회.
// glViewport(x,y,w,h): NDC 좌표를 프레임버퍼의 어느 위치/크기에 대응시킬지 설정.
//   x,y는 왼쪽 아래 기준. 도형 크기를 측정하거나 지우거나 그리는 함수가 아니다.
// side = min(screenWidth,screenHeight): 창 안에 들어가는 가장 큰 정사각형 한 변.
//   도형의 최소 경계 사각형이 아니다. 물체가 움직여도 뷰포트는 따라가지 않는다.
// 1920x1080이면 side=1080, glViewport(420,0,1080,1080). 좌우 420픽셀 여백.
// 가로/세로 투영 범위가 같은 길이이므로 정사각형 뷰포트로 비율을 유지한다.
// 전체 창을 사용하려면 대신 projection의 종횡비를 보정하는 방식도 가능하다.
//
// glClearColor: 지울 색 설정. glClear: 실제 색/깊이 지우기.
// 현재 시저 테스트를 사용하지 않으므로 glClear는 뷰포트만이 아니라 전체를 지운다.
// 매 프레임 전체를 검정으로 지운 뒤 새 그림을 그리므로 이동 잔상이 남지 않는다.
// 크기 콜백은 화면 크기를 저장하고 전체 뷰포트를 설정하지만,
// 실제 그리기 직전 DrawScene이 중앙 정사각형 뷰포트로 다시 설정한다.
//
// [직교투영] 9. view와 glm::ortho
// view(1.0f)는 단위행렬: 카메라 좌표 변환을 추가하지 않는다.
// 기본 GLM/OpenGL 관례에서 원점 기준 -Z 방향을 보는 좌표계로 이해한다.
// 기존 큐브는 lookAt으로 비스듬히 봤지만, 이번에는 model로 도형을 30도씩 돌린다.
// glm::ortho(left,right,bottom,top,near,far)는 CPU에서 직교 투영 행렬을 만든다.
//   직접 그리거나 OpenGL 상태를 바꾸지 않음. uniform으로 보내서 GLSL에서 곱해야 함.
// 현재 ortho(-1,1,-1,1,-3,3): 카메라 기준 X/Y -1~1 범위를 담는다.
// 기본 오른손 설정에서 near/far 평면 Z는 -near/-far. 현재 Z 범위는 -3~3.
//   직교 투영에서는 이런 음수 near도 가능. 원근 투영 near 조건과 혼동하지 말 것.
// 직교 투영: 깊이가 달라도 같은 크기의 물체는 같은 크기로 투영됨.
// Z는 없어지는 것이 아니라 깊이 계산에 남는다.
// XY 범위를 -2~2로 넓히면 같은 물체가 더 작게 보인다(더 넓은 공간을 담으므로).
// projection의 범위 단위는 픽셀이 아니라 장면 좌표 단위다.
//
// [DrawScene] 10. 한 프레임의 그리기 순서
// 1) 화면 크기 유효성 검사 -> 전체 색/깊이 지우기 -> glUseProgram.
// 2) 중앙 정사각형 뷰포트 설정 -> view/projection 계산 및 uniform 전달.
// 3) VAO 선택 -> depthTest 값에 따라 GL_DEPTH_TEST 활성/비활성.
// 4) axisModel=Rx(30)*Ry(30) 전달 -> glDrawArrays(GL_LINES,54,6).
// 5) 도형 model=T(position)*Rx(angleX)*Ry(angleY) 전달.
// 6) glPolygonMode로 선/면 설정 -> 선택된 도형 범위 그리기 -> GL_FILL 복구.
// 화면 표시는 이 함수 밖의 glfwSwapBuffers가 수행한다.
//
// glDrawArrays(GL_TRIANGLES,0,36): 0번부터 정점 36개 -> 삼각형 12개.
// glDrawArrays(GL_TRIANGLES,36,18): 36번부터 정점 18개 -> 삼각형 6개.
// glDrawArrays(GL_LINES,54,6): 54번부터 정점 6개 -> 선 3개.
// 두 번째 인수는 바이트 오프셋이 아니라 시작 정점 번호, 세 번째는 정점 개수.
// objectType=0이면 도형 draw 호출은 없고 이미 그린 축만 보인다.
//
// [행렬] 11. 도형을 제자리에서 돌린 다음 이동하는 이유
// model = translate(I, position);
// model = rotate(model, radians(angleX), X축);
// model = rotate(model, radians(angleY), Y축);
// GLM의 이 사용 방식은 기존 행렬 오른쪽에 변환을 곱한다: M=T*Rx*Ry.
// 열벡터 정점에는 오른쪽부터 Y회전 -> X회전 -> 이동 순서로 적용된다.
// R*T라면 이동한 좌표까지 원점 중심으로 회전하여 공전하는 것처럼 보일 수 있다.
// 현재 순서에서는 로컬 원점이 최종적으로 objectPosition에 고정된다.
// '자기 중심'은 정확히 로컬 원점이다. 사각뿔 질량중심을 따로 구한 것은 아니다.
// X/Y를 어느 순서로 눌러도 행렬 곱 순서는 Rx*Ry로 고정이다.
// angle은 도 단위로 저장, glm::rotate에는 radians(angle)로 라디안 변환해서 전달.
//
// 축과 도형은 model을 따로 보낸다:
//   축용 model 전달 -> 축 draw -> 도형용 model 전달 -> 도형 draw.
// 같은 셰이더를 재사용하지만 각 draw는 그때의 uniform 값을 사용한다.
// 다음 model 전달이 앞선 축 그리기를 소급해서 바꾸지 않는다.
// 축은 고정된 회전만 사용하므로 도형을 움직여도 따라가지 않는다.
// 비스듬하게 그려진 축과 objectPosition의 월드 XY 이동 방향은 동일하지 않을 수 있다.
//
// [GLSL] 12. C++에서 화면까지 연결
// 위치 배열 -> 위치 VBO -> VAO 속성 0 -> layout(location=0) in vec3 vPosition.
// 색상 배열 -> 색상 VBO -> VAO 속성 1 -> layout(location=1) in vec3 vColor.
// 정점 속성은 정점마다 달라짐. uniform은 한 draw에서 공통이며 다음 draw 전에 변경 가능.
// glGetUniformLocation(program,"model"): GLSL의 model 위치 찾기. 이름이 일치해야 함.
// glUniformMatrix4fv(loc,1,GL_FALSE,&model[0][0]): 행렬 1개를 전치 없이 전달.
//   GLM 기본 저장 형식에 맞는 방식. 먼저 glUseProgram으로 프로그램을 선택해야 한다.
//
// vertex.glsl:
//   gl_Position = projection * view * model * vec4(vPosition, 1.0);
//   out_Color = vColor;
// 순서: 로컬 좌표 -> model -> 월드 -> view -> 카메라 -> projection -> 클립 좌표.
// vec4(...,1)는 위치를 동차좌표로 확장. w=1이라 이동 성분도 적용된다.
// gl_Position은 픽셀 좌표가 아니다. 이후 OpenGL이 클리핑 및 w 나눗셈을 처리한다.
// w로 나눈 NDC를 뷰포트에 대응시켜 화면 위치를 얻는다.
//   화면X = viewportX + (ndcX+1)/2 * viewportWidth (경계 좌표 기준).
//   NDC -1은 왼쪽 경계, 0은 가운데, +1은 오른쪽 경계.
//
// 예: 회전=0, 입력정점=(.5,.5,.5), 이동=(.2,0,0)이라고 가정하면
//   model 후=(.7,.5,.5), view는 그대로,
//   현재 기본 GLM ortho 후 클립=(.7,.5,-.5/3,1), w=1이므로 NDC도 동일.
//   뷰포트(420,0,1080,1080)에서 화면 위치=(1338,810).
// 실제 초기 각도는 30/30이므로 이 예와 다름. 예는 계산 순서 설명용이다.
//
// 정점 색 출력 -> 삼각형 내부 보간 -> fragment.glsl의 in vec3 out_Color.
//   FragColor = vec4(out_Color,1.0); // RGB에 알파 1을 붙여 색 출력.
// 깊이 검사 등을 통과한 프래그먼트의 색이 버퍼에 반영 -> SwapBuffers로 표시.
// 알파만 .5로 바꿔도 블렌딩 설정이 없으면 일반적인 반투명이 완성되지는 않는다.
//
// [깊이] 13. 은면 처리와 선/면 표시
// GL_DEPTH_TEST: 겹친 표면의 깊이를 비교. 기본 비교는 GL_LESS.
//   현재 일반적인 깊이 설정에서 가까운 표면이 작은 깊이값을 갖는다.
//   비활성화하면 뒤쪽 면도 나중에 그려졌다는 이유로 앞쪽을 덮을 수 있다.
//   이전 프레임 깊이가 남지 않도록 매 프레임 깊이 버퍼도 지운다.
// 이 실습에는 GL_CULL_FACE를 켜는 코드가 없다. 뒷면 제거와 깊이 검사는 별개다.
// 축에도 깊이 검사가 적용되므로 축이 무조건 도형 위에 보이는 것은 아니다.
//
// glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL):
//   앞/뒷면 모두 삼각형 테두리로 그릴지 내부를 채울지 설정.
//   GL_LINE은 큐브 외곽만이 아니라 한 사각형을 나누는 삼각형 대각선도 보일 수 있음.
//   GL_FILL은 면 채우기이며 조명/재질을 추가하는 기능이 아니다.
// 마지막 GL_FILL 복구는 OpenGL 상태 복구. C++ wireframe 변수는 그대로다.
//
// [수정위치] 14. 시험 요구사항별 찾아갈 곳
// 배경색: DrawScene의 glClearColor.
// 도형 모양/추가: InitBuffer의 positions, colors 크기/생성, draw 시작점/개수.
// 색상/그라데이션: InitBuffer의 colors 계산. 모든 정점 같은 색이면 단색.
// 이동 속도: InputProcess의 0.6f. 회전 속도: UpdateAnimation의 60.0f.
// 초기 자세/리셋 자세: angleX/Y 초기값 및 S 처리의 30.0f.
// 키 변경/일회성 기능: KeyCallback. 연속 이동 키: InputProcess.
// 일시정지만 필요하면 rotateX=rotateY=0. 현재 S는 위치/각도도 함께 초기화함.
// 크기 변경: 도형 model 계산 끝에 model=glm::scale(model, glm::vec3(배율));
//   이때 M=T*Rx*Ry*S가 되어 정점에는 크기 -> Y회전 -> X회전 -> 이동 순서.
// 카메라 변경: view를 glm::lookAt(eye,target,up)으로 계산하여 전달.
// 보이는 공간 범위: glm::ortho의 좌우상하 값. 화면 배치 영역: glViewport.
// 도형 여러 개: 동일 VAO로 model을 바꿔 uniform 전달 후 draw를 반복.
//
// [추적] 15. 입력 하나가 화면으로 이어지는 예
// X 누름 -> PollEvents 중 KeyCallback -> rotateX=1 저장
// -> UpdateAnimation이 angleX 증가 -> DrawScene이 새 model 생성
// -> uniform 전달 -> 버텍스 셰이더의 위치 변환 -> 회전된 화면 표시.
// X를 놓아도 방향이 남아 회전 지속. 방향키는 놓으면 상태 검사에서 빠져 이동 정지.
// C/P는 위치/각도/방향을 초기화하지 않으므로 도형 전환해도 변환 상태가 유지된다.
// 선택 전에 X를 눌러 방향을 저장할 수도 있다. C/P 선택 후 회전이 시작된다.
// S와 방향키를 동시에 누르면 콜백 리셋 직후 InputProcess에서 다시 조금 이동 가능.
//
// 구분 암기: 입력 -> 상태 / 시간 -> 각도 / model -> 물체 배치
//            view -> 카메라 기준 / projection -> 투영 범위 / viewport -> 화면 대응.
// ============================================================================
