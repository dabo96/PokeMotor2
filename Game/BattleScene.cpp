#include "BattleScene.h"
#include "../Rendering/Primitives.h"
#include "../Core/Pokemon/PlayerTeam.h"
#include "../Core/Pokemon/PokemonDB.h"
#include <iostream>

BattleScene::BattleScene() : Scene("Battle") {
    hdrEnvironmentPath = "Assets/Textures/kloofendal_48d_partly_cloudy_puresky_4k.hdr";
    directionalLightDir = glm::vec3(-0.3f, -0.8f, -0.4f);
}

void BattleScene::OnEnter() {
    Scene::OnEnter();

    // Color based on wild Pokemon type
    auto* wildSp = pokemon::PokemonDB::Instance().GetSpecies(mWildPokemon.speciesName);
    glm::vec3 wildColor(0.8f, 0.3f, 0.3f); // default red
    if (wildSp) {
        switch (wildSp->type1) {
            case pokemon::Type::Fire:     wildColor = glm::vec3(0.9f, 0.4f, 0.2f); break;
            case pokemon::Type::Water:    wildColor = glm::vec3(0.2f, 0.4f, 0.9f); break;
            case pokemon::Type::Grass:    wildColor = glm::vec3(0.2f, 0.7f, 0.3f); break;
            case pokemon::Type::Electric: wildColor = glm::vec3(0.9f, 0.8f, 0.2f); break;
            case pokemon::Type::Flying:   wildColor = glm::vec3(0.6f, 0.7f, 0.9f); break;
            case pokemon::Type::Poison:   wildColor = glm::vec3(0.6f, 0.3f, 0.7f); break;
            case pokemon::Type::Bug:      wildColor = glm::vec3(0.5f, 0.7f, 0.2f); break;
            default:                      wildColor = glm::vec3(0.7f, 0.7f, 0.7f); break;
        }
    }

    mPlayerModel   = Primitives::CreateSphere(0.8f, 16, 8, glm::vec3(0.2f, 0.6f, 1.0f));
    mWildModel     = Primitives::CreateSphere(0.8f, 16, 8, wildColor);
    mPlatformModel = Primitives::CreateCube(1.0f, glm::vec3(0.35f, 0.35f, 0.35f));

    // Player platform (left/front)
    auto pPlat = CreateEntity("PlayerPlatform");
    auto& ppt = GetRegistry().AddComponent<ecs::TransformComponent>(pPlat);
    ppt.position = glm::vec3(-3.0f, -0.5f, 2.0f);
    ppt.scale = glm::vec3(2.5f, 0.3f, 2.5f);
    auto& ppr = GetRegistry().AddComponent<ecs::RenderComponent>(pPlat);
    ppr.model = mPlatformModel.get();

    // Wild platform (right/back)
    auto wPlat = CreateEntity("WildPlatform");
    auto& wpt = GetRegistry().AddComponent<ecs::TransformComponent>(wPlat);
    wpt.position = glm::vec3(3.0f, -0.5f, -2.0f);
    wpt.scale = glm::vec3(2.5f, 0.3f, 2.5f);
    auto& wpr = GetRegistry().AddComponent<ecs::RenderComponent>(wPlat);
    wpr.model = mPlatformModel.get();

    // Player Pokemon sphere
    auto pPkmn = CreateEntity("PlayerPokemon");
    auto& ppkt = GetRegistry().AddComponent<ecs::TransformComponent>(pPkmn);
    ppkt.position = glm::vec3(-3.0f, 0.5f, 2.0f);
    auto& ppkr = GetRegistry().AddComponent<ecs::RenderComponent>(pPkmn);
    ppkr.model = mPlayerModel.get();

    // Wild Pokemon sphere
    auto wPkmn = CreateEntity("WildPokemon");
    auto& wpkt = GetRegistry().AddComponent<ecs::TransformComponent>(wPkmn);
    wpkt.position = glm::vec3(3.0f, 0.5f, -2.0f);
    auto& wpkr = GetRegistry().AddComponent<ecs::RenderComponent>(wPkmn);
    wpkr.model = mWildModel.get();

    // Light
    auto light = CreateEntity("BattleLight");
    auto& lt = GetRegistry().AddComponent<ecs::TransformComponent>(light);
    lt.position = glm::vec3(0.0f, 8.0f, 0.0f);
    auto& pl = GetRegistry().AddComponent<ecs::PointLightComponent>(light);
    pl.color = glm::vec3(1.0f, 0.95f, 0.9f);
    pl.intensity = 30.0f;

    // Start battle
    auto* playerPkmn = pokemon::PlayerTeam::Instance().GetFirstAlive();
    if (playerPkmn) {
        mBattle.StartWild(*playerPkmn, mWildPokemon);
    }

    mFinished = false;
    std::cout << "BattleScene: Battle started vs " << mWildPokemon.DisplayName()
              << " Lv." << mWildPokemon.level << std::endl;
}

void BattleScene::OnExit() {
    mPlayerModel.reset();
    mWildModel.reset();
    mPlatformModel.reset();
    Scene::OnExit();
}

void BattleScene::Update(float dt) {
    Scene::Update(dt);
    mBattle.Update(dt);

    if (mBattle.GetState() == pokemon::BattleState::Ended) {
        mFinished = true;
    }
}
