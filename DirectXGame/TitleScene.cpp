#include "TitleScene.h"
#include <algorithm>
#include <cmath>
using namespace KamataEngine;

static uint32_t TryLoad(const char* p1, const char* p2 = nullptr) {
	uint32_t h = TextureManager::Load(p1);
	if (!h && p2)
		h = TextureManager::Load(p2);
	return h;
}

void TitleScene::Initialize() {
	texBG_ = TryLoad("gameTitle.png", "Resources/gameTitle.png");
	texLogo_ = TryLoad("titleName.png", "Resources/titleName.png");
	texPress_ = TryLoad("pressSpace.png", "Resources/pressSpace.png");

	spBG_ = Sprite::Create(texBG_, {0.0f, 0.0f}, {1, 1, 1, 1});
	if (spBG_)
		spBG_->SetSize({1280.0f, 720.0f});


	const float logoW = 700.0f, logoH = logoW;
	const float marginX = 320.0f, marginY = -80.0f;
	spLogo_ = Sprite::Create(texLogo_, {marginX, marginY}, {1, 1, 1, 1});
	if (spLogo_)
		spLogo_->SetSize({logoW, logoH});

	const float pressW = 700.0f, pressH = pressW;
	const float pressX = 300.0f, pressY = 660.0f - pressH * 0.5f;
	spPress_ = Sprite::Create(texPress_, {pressX, pressY}, {1, 1, 1, 1});
	if (spPress_)
		spPress_->SetSize({pressW, pressH});

	// --- 3Dカメラ ---
	camera_.farZ = 1000.0f;
	camera_.Initialize();
	camera_.translation_ = {0.0f, 2.0f, -10.0f}; // Zは環境に合わせて符号調整
	camera_.UpdateMatrix();

	// --- モデル読み込み（GameSceneと同じOBJ名を使う想定） ---
	mdlPlayer_ = Model::CreateFromOBJ("player", true);
	mdlEnemy_ = Model::CreateFromOBJ("enemy", true);

	// --- スカイドーム ---
	mdlSkydome_ = Model::CreateFromOBJ("sky_sphere", true);

	// スカイ用テクスチャ（GameSceneで sample.png を使ってたならそれでもOK）
	// 例：Resources/sky.png みたいなのがあるなら差し替え
	texSky_ = TryLoad("sample.png", "Resources/sample.png");

	// Skydome初期化（GameSceneと同じ）
	skydome_.Initialize(mdlSkydome_, &camera_, texSky_);


	// --- WT初期化 ---
	wtPlayer_.Initialize();
	wtEnemy_.Initialize();
	wtDeco1_.Initialize();
	wtDeco2_.Initialize();

	// --- 配置（まずは見えること優先の仮値） ---
	wtPlayer_.translation_ = {-4.2f, 0.0f, 1.0f};
	wtPlayer_.scale_ = {2.1f, 2.1f, 2.1f};
	wtPlayer_.rotation_ = {0.0f, 0.4f, 0.0f};

	wtEnemy_.translation_ = {4.2f, 0.0f, 1.0f};
	wtEnemy_.scale_ = {2.0f, 2.0f, 2.0f};
	wtEnemy_.rotation_ = {0.0f, -0.6f, 0.0f};



}

void TitleScene::Update() {
	t_ += 1.0f / 60.0f;

	if (spPress_) {
		float a = 0.7f + 0.3f * std::sin(t_ * 6.0f);
		spPress_->SetColor({1, 1, 1, a});
	}

	// 決定（重複していた分は削除）
	if (Input::GetInstance()->TriggerKey(DIK_SPACE) || Input::GetInstance()->TriggerKey(DIK_RETURN)) {
		finished_ = true;
		bgmFadeOut_ = true;
	}

	// フェードアウト（0.6秒）
	if (bgmFadeOut_ && bgmVoice_ != -1) {
		auto* au = Audio::GetInstance();
		const float fadeSec = 0.6f;
		bgmVol_ = std::max(0.0f, bgmVol_ - (1.0f / fadeSec) * (1.0f / 60.0f));
		au->SetVolume(bgmVoice_, bgmVol_);
		if (bgmVol_ <= 0.0f) {
			au->StopWave(bgmVoice_);
			bgmVoice_ = -1;
		}
	}

	const float dt = 1.0f / 60.0f;
	introSpin_ += dt;

	// ゆらゆら（Yだけ上下）
	wtPlayer_.translation_.y = 0.08f * std::sin(introSpin_ * 2.0f);
	wtEnemy_.translation_.y = 0.06f * std::sin(introSpin_ * 2.2f + 1.2f);

	// 少しだけ回す（見栄えが一気にタイトルっぽくなる）
	wtPlayer_.rotation_.y = 0.4f + 0.15f * std::sin(introSpin_ * 1.3f);
	wtEnemy_.rotation_.y = -0.6f + 0.12f * std::sin(introSpin_ * 1.1f);

	// 飾りは回転＆脈動
	wtDeco1_.rotation_.y += 1.2f * dt;
	float pulse = 0.30f + 0.07f * std::sin(introSpin_ * 5.0f);
	wtDeco1_.scale_ = {pulse, pulse, pulse};

	// スカイドーム更新
	skydome_.Update();

	// カメラを動かしてるならここで更新（今は固定だけど一応）
	camera_.UpdateMatrix();
}

void TitleScene::Draw() {
	auto* dx = DirectXCommon::GetInstance();

	// ===== 3Dパス =====
	Model::PreDraw(dx->GetCommandList());

	UpdateWorldTransform(wtPlayer_);
	UpdateWorldTransform(wtEnemy_);
	UpdateWorldTransform(wtDeco1_);
	UpdateWorldTransform(wtDeco2_);

	if (mdlPlayer_)
		mdlPlayer_->Draw(wtPlayer_, camera_);
	if (mdlEnemy_)
		mdlEnemy_->Draw(wtEnemy_, camera_);
	if (mdlParticle_) {
		mdlParticle_->Draw(wtDeco1_, camera_);
		mdlParticle_->Draw(wtDeco2_, camera_);
	}

	// ★スカイドームは最後
	skydome_.Draw();

	Model::PostDraw();

	// ===== 2Dパス（UI） =====
	Sprite::PreDraw(dx->GetCommandList(), Sprite::BlendMode::kNormal);
	if (spLogo_)
		spLogo_->Draw();
	if (spPress_)
		spPress_->Draw();
	Sprite::PostDraw();
}
