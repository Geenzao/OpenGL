#include "MiniGL/App.h"

class AppSimple : public mgl::App
{
public:
    AppSimple(int width, int height) : App(width, height, 4, 6) {};

protected:
    // résolution de la shadow map (plus grand = ombres plus nettes, plus lourd)
    static constexpr int SHADOW_SIZE = 2048;

    // --- réglages à ajuster selon la taille de ton modèle ---
    static constexpr float FLOOR_Y = -2.f;       // hauteur du sol (sous le sac à dos)
    static constexpr float FLOOR_HALF_SIZE = 10.f;
    static constexpr float LIGHT_AREA = 15.f;    // demi-taille de la zone vue par la lumière

    void Init() override
    {
        // camera
        m_camera = std::make_unique<mgl::Camera>(glm::vec3(0, 0, 0), m_window.AspectRatio(), 70.f, .01f, 1000.f);

        // shader principal
        s.AddShaderFromFile(mgl::gpu::Shader::ShaderSource(mgl::gpu::Shader::Vertex, "shaders/default.vert"));
        s.AddShaderFromFile(mgl::gpu::Shader::ShaderSource(mgl::gpu::Shader::Fragment, "shaders/default.frag"));
        s.Create();

        // shader de la passe de profondeur (vue depuis la lumière)
        m_depthShader.AddShaderFromFile(mgl::gpu::Shader::ShaderSource(mgl::gpu::Shader::Vertex, "shaders/shadow.vert"));
        m_depthShader.AddShaderFromFile(mgl::gpu::Shader::ShaderSource(mgl::gpu::Shader::Fragment, "shaders/shadow.frag"));
        m_depthShader.Create();

        // framebuffer qui ne contient qu'une texture de profondeur : la shadow map
        m_shadowFbo = std::make_unique<mgl::gpu::Framebuffer>(SHADOW_SIZE, SHADOW_SIZE);
        mgl::gpu::Texture::TextureDesc depthDesc =
        {
            .target = mgl::gpu::Texture::TextureTarget::Target2D,
            .width = SHADOW_SIZE,
            .height = SHADOW_SIZE,
            .format = mgl::gpu::Texture::PixelFormat::DepthComponent,
            .dataType = mgl::gpu::GLUtils::DataType::Float,
            .minFilter = mgl::gpu::Texture::Filtering::Nearest,
            .magFilter = mgl::gpu::Texture::Filtering::Nearest,
            .wrapMode = mgl::gpu::Texture::WrapMode::ClampToBorder
        };
        m_shadowMap = std::make_shared<mgl::gpu::Texture>(depthDesc);
        m_shadowFbo->Attach(mgl::gpu::Framebuffer::Attachment::Depth, m_shadowMap);

        // pas de couleur dans ce framebuffer : on le dit à OpenGL, sinon il est jugé incomplet
        glNamedFramebufferDrawBuffer(m_shadowFbo->Handle(), GL_NONE);
        glNamedFramebufferReadBuffer(m_shadowFbo->Handle(), GL_NONE);
        if (glCheckNamedFramebufferStatus(m_shadowFbo->Handle(), GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::cerr << "Le framebuffer de la shadow map est incomplet\n";
        m_shadowFbo->Unbind(mgl::gpu::Framebuffer::Type::ReadWrite);

        // meshes to draw : le sac à dos (index 0) et un sol (index 1) pour recevoir l'ombre
        m_meshes.push_back(std::move(mgl::Mesh("resources/models/backpack.obj")));
        m_models.push_back(glm::mat4(1.f));
        m_useTexture.push_back(1);
        m_colors.push_back(glm::vec3(.8f));

        m_meshes.push_back(mgl::Mesh::GeneratePlane(FLOOR_HALF_SIZE));
        m_models.push_back(glm::translate(glm::mat4(1.f), glm::vec3(0.f, FLOOR_Y, 0.f)));
        m_useTexture.push_back(0);
        m_colors.push_back(glm::vec3(.6f, .6f, .65f));

        t = std::make_unique<mgl::gpu::Texture>(mgl::gpu::Texture::TextureTarget::Target2D, "resources/models/diffuse.jpg", true);

        mgl::gpu::GLUtils::ClearColor({.2f, .2f, .2f, 1.f});
        mgl::gpu::GLUtils::SetDepthTesting(true);
        mgl::gpu::GLUtils::SetViewportSize(m_window.Width(), m_window.Height());
    }

    void Render() override
    {
        m_gpuDeltaTime.Begin();

        // --- la lumière : direction dans laquelle elle voyage ---
        const glm::vec3 lightDirection = glm::normalize(glm::vec3(1.f, -1.f, -1.f));
        // on place une "caméra de lumière" en arrière de la scène, qui regarde l'origine
        const glm::vec3 lightPos = -lightDirection * 20.f;
        const glm::mat4 lightView = glm::lookAt(lightPos, glm::vec3(0.f), glm::vec3(0.f, 1.f, 0.f));
        // projection orthographique : adaptée à une lumière directionnelle
        const glm::mat4 lightProj = glm::ortho(-LIGHT_AREA, LIGHT_AREA, -LIGHT_AREA, LIGHT_AREA, 1.f, 60.f);
        const glm::mat4 lightSpace = lightProj * lightView;

        // --- PASSE 1 : on dessine la scène depuis la lumière, on ne garde que la profondeur ---
        m_shadowFbo->Bind(mgl::gpu::Framebuffer::Type::Write);   // règle aussi le viewport sur la taille de la shadow map
        mgl::gpu::GLUtils::SetDepthTesting(true);
        mgl::gpu::GLUtils::Clear();

        m_depthShader.Bind();
        m_depthShader.UniformData("lightSpaceMatrix", lightSpace);
        for (size_t i = 0; i < m_meshes.size(); i++)
        {
            m_depthShader.UniformData("modelMatrix", m_models[i]);
            m_meshes[i].Draw();
        }
        m_shadowFbo->Unbind(mgl::gpu::Framebuffer::Type::Write);

        // --- PASSE 2 : rendu normal depuis la caméra, avec la shadow map en entrée ---
        mgl::gpu::GLUtils::SetViewportSize(m_window.Width(), m_window.Height());
        mgl::gpu::GLUtils::Clear();

        s.Bind();
        s.UniformData("lightDirection", lightDirection);
        s.UniformData("lightColor", glm::vec3(1.f));
        s.UniformData("viewMatrix", m_camera->View());
        s.UniformData("projectionMatrix", m_camera->Projection());
        s.UniformData("lightSpaceMatrix", lightSpace);

        t->Bind(0);                        // texture du sac à dos, unité 0
        s.UniformData("albedo", 0);
        m_shadowMap->Bind(1);              // shadow map, unité 1
        s.UniformData("shadowMap", 1);

        for (size_t i = 0; i < m_meshes.size(); i++)
        {
            s.UniformData("modelMatrix", m_models[i]);
            s.UniformData("useTexture", m_useTexture[i]);
            s.UniformData("baseColor", m_colors[i]);
            m_meshes[i].Draw();
        }

        m_gpuDeltaTime.End();
    }

private:
    mgl::gpu::Shader s;
    mgl::gpu::Shader m_depthShader;
    std::unique_ptr<mgl::gpu::Texture> t;
    std::unique_ptr<mgl::gpu::Framebuffer> m_shadowFbo;
    std::shared_ptr<mgl::gpu::Texture> m_shadowMap;
    std::vector<glm::mat4> m_models;
    std::vector<glm::vec3> m_colors;
    std::vector<int> m_useTexture;
};