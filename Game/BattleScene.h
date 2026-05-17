#pragma once
#include "../Core/Scene/Scene.h"
#include "../Core/Pokemon/BattleSystem.h"
#include "../Core/Pokemon/PokemonData.h"
#include "../Rendering/Model.h"
#include <memory>

class BattleScene : public scene::Scene {
public:
    BattleScene();
    void OnEnter() override;
    void OnExit() override;
    void Update(float dt) override;

    // Set the wild Pokemon before pushing the scene
    void SetWildPokemon(const pokemon::Pokemon& wild) { mWildPokemon = wild; }

    // Access battle system for UI drawing
    pokemon::BattleSystem& GetBattle() { return mBattle; }
    bool IsFinished() const { return mFinished; }

private:
    pokemon::BattleSystem mBattle;
    pokemon::Pokemon mWildPokemon;
    bool mFinished = false;

    // Visual models
    std::shared_ptr<Model> mPlayerModel;
    std::shared_ptr<Model> mWildModel;
    std::shared_ptr<Model> mPlatformModel;
};
