#include "sprite_frames_loader.hpp"

#include <exception>
#include <utility>
#include <vector>

#include "core/resource/atx/atmo_format.hpp"
#include "core/resource/auto_register_loader.hpp"
#include "core/resource/resource_manager.hpp"
#include "project/file_system.hpp"
#include "server/rendering/rendering_server.hpp"

namespace atmo::core::resource
{
    namespace
    {
        std::shared_ptr<SpriteFrames> LoadImage(const std::string &path)
        {
            std::shared_ptr<Texture2d> texture = ResourceManager::GetInstance().getResource<Texture2d>(path);
            const types::Vector2i size = texture->size();

            SpriteAnimation animation{ .name = std::string(image::extension::DEFAULT_ANIMATION_NAME), .frames = {} };
            animation.frames.push_back({ { 0.0f, 0.0f }, { static_cast<float>(size.x), static_cast<float>(size.y) } });

            std::vector<SpriteAnimation> animations;
            animations.push_back(std::move(animation));
            return std::make_shared<SpriteFrames>(std::move(texture), size, std::move(animations));
        }
    } // namespace

    std::shared_ptr<SpriteFrames> SpriteFramesLoader::load(const std::string &path)
    {
        auto &server = server::rendering::RenderingServer::Instance();
        if (!server.isInitialized())
            throw LoadException("the RenderingServer is not initialized");

        types::Vector2i frame_size{};
        SpriteAtlas atlas;
        try {
            if (!path.ends_with(".atx"))
                return LoadImage(path);

            const auto image = image::extension::AtmoFormat::Parse(project::FileSystem::OpenFile(path).readAll());
            frame_size = { image.width(), image.height() };
            atlas = SpriteFrames::PackAtlas(image);
        } catch (const std::exception &e) {
            throw LoadException("Sprite frames " + path + " could not be loaded: " + e.what());
        }

        const server::rendering::TextureRid rid = server.texture2dCreate({ .size = atlas.size, .debug_name = path }, atlas.pixels);
        if (!rid.isValid())
            throw LoadException("Failed to create the texture for " + path);

        return std::make_shared<SpriteFrames>(std::make_shared<Texture2d>(rid, atlas.size), frame_size, std::move(atlas.animations));
    }
} // namespace atmo::core::resource

ATMO_REGISTER_RESOURCE_LOADER(
    atmo::core::resource::SpriteFrames, atmo::core::resource::SpriteFramesLoader, .display_name = "Sprite frames",
    .extensions = { ".atx", ".png", ".jpg", ".jpeg", ".bmp" });
