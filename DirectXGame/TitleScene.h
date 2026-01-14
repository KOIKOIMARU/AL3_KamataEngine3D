#pragma once
#include "KamataEngine.h"
#include "Transform.h"
#include "CameraController.h"
#include "Skydome.h"


class TitleScene {
public:
	void Initialize();
	void Update();
	void Draw();

	bool IsFinished() const { return finished_; }

private:
	KamataEngine::Sprite* spBG_ = nullptr;
	KamataEngine::Sprite* spLogo_ = nullptr;
	KamataEngine::Sprite* spPress_ = nullptr;

	uint32_t texBG_ = 0;
	uint32_t texLogo_ = 0;
	uint32_t texPress_ = 0;

	float t_ = 0.0f;
	bool finished_ = false;

// --- BGM ---
	int bgmData_ = 0;      // waveハンドル
	int bgmVoice_ = -1;    // 再生ボイスID
	float bgmVol_ = 0.65f; // 初期音量
	bool bgmFadeOut_ = false;

	// --- 3D ---
	KamataEngine::Camera camera_;

	KamataEngine::Model* mdlPlayer_ = nullptr;
	KamataEngine::Model* mdlEnemy_ = nullptr;
	KamataEngine::Model* mdlParticle_ = nullptr; // きらきら用（任意）

	KamataEngine::WorldTransform wtPlayer_;
	KamataEngine::WorldTransform wtEnemy_;
	KamataEngine::WorldTransform wtDeco1_; // 任意の飾り
	KamataEngine::WorldTransform wtDeco2_; // 任意

	float introSpin_ = 0.0f;

	// --- Skydome ---
	KamataEngine::Model* mdlSkydome_ = nullptr;
	Skydome skydome_;
	uint32_t texSky_ = 0; // スカイ用テクスチャ（必要なら）
};
