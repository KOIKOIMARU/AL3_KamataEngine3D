#include "GameScene.h"
#include "Transform.h"
#include <algorithm> // std::min, std::max, remove_if
#include <cmath>     // std::cos, std::sin


using namespace KamataEngine;

void GameScene::Initialize() {

	// マップチップフィールドの初期化
	mapChipField_ = new MapChipField();
	mapChipField_->LoadMapChipCsv("Resources/block_easy.csv");

	// ★ 追加：イベント層
	mapChipField_->LoadEventCsv("Resources/event.csv");


	// ファイルを指定してテクスチャを読み込む
	textureHandle_ = TextureManager::Load("sample.png");


	
	// 3Dモデルの生成
	playerModel_ = Model::CreateFromOBJ("player",true);
	enemyModel_ = Model::CreateFromOBJ("enemy", true);
	particleModel_ = Model::CreateFromOBJ("particle", true);
	modelSkydome_ = Model::CreateFromOBJ("sky_sphere", true);

	// モデルブロックの生成
	modelBlock_ = Model::Create();


	// カメラの初期化
	camera_.farZ = 1000.0f;
	camera_.Initialize();

	// デバッグカメラの初期化
	debugCamera_ = new DebugCamera(1280,720);

	// 座標をマップチップ番号で指定
	// プレイヤー
	// 左端から 7 タイル右にずらす（幅が小さいマップでも安全）
	const uint32_t spawnX = std::min<uint32_t>(3, mapChipField_->GetNumHorizontal() - 2);
	const uint32_t spawnY = 16;
	Vector3 playerPosition = mapChipField_->GetMapChipPositionByIndex(spawnX, spawnY);

	uint32_t fgTex = TextureManager::Load("bg/festival.png");
	fgOverlay_ = Sprite::Create(fgTex, {0, 0}, {1, 1, 1, 1});
	fgOverlay_->SetSize({1280, 720}); // 画面サイズに合わせる

	// 自キャラの初期化
	player_ = new Player();
	player_->Initialize(playerModel_,&camera_,playerPosition);

	SpawnAheadEnemies_(); // ★追加：開幕分を先に湧かせる

	/* 敵の初期化
	for (int32_t i = 0; i < 3; ++i) {
		Enemy* newEnemy = new Enemy();
		Vector3 enemyPosition = mapChipField_->GetMapChipPositionByIndex(5+i, 18);
		newEnemy->Initialize(enemyModel_, &camera_, enemyPosition);

		enemies_.push_back(newEnemy);
	}*/

	   // ★ 最初のボスゲート列を探す
	for (uint32_t x = 0; x < mapChipField_->GetNumHorizontal(); ++x) {
		if (!mapChipField_->GetEventsInColumn(x, EventChipType::kBossGate).empty()) {
			bossGateX_ = x;
			break;
		}
	}

	wtEnemyBullet_.Initialize();

	wtDanmaku_.Initialize();

	wtPlayerBullet_.Initialize();

	wtSpark_.Initialize();
	wtPickup_.Initialize();


	// 仮生成
	deathParticles_ = new DeathParticles();
	deathParticles_->Initialize(particleModel_, &camera_, playerPosition);

	// 天球の初期化
	skydome_.Initialize(modelSkydome_, &camera_, textureHandle_);

	// ★ボスHPバー（右上）
	const float screenW = 1280.0f;
	uint32_t white = TextureManager::Load("white1x1.png"); // 既にロード済みなら使い回しでOK

	float x = screenW - bossHpMarginR_ - bossHpBarW_;
	float y = bossHpMarginT_;

	bossHpBack_ = Sprite::Create(white, {x, y}, {0, 0, 0, 0.55f});
	bossHpBack_->SetSize({bossHpBarW_, bossHpBarH_});

	bossHpFill_ = Sprite::Create(white, {x, y}, {0.95f, 0.25f, 0.25f, 0.95f});
	bossHpFill_->SetSize({bossHpBarW_, bossHpBarH_});


	GenerateBlocks();

// …map/load 後
	cameraController_ = new CameraController();
	cameraController_->SetCamera(&camera_);
	cameraController_->SetTarget(player_);

	// 可動域はマップから
	const float left = mapChipField_->GetMapChipPositionByIndex(0, 0).x - 4.0f;
	const float right = mapChipField_->GetMapChipPositionByIndex(mapChipField_->GetNumHorizontal() - 1, 0).x + 4.0f;
	const float top = mapChipField_->GetMapChipPositionByIndex(0, 0).y + 2.0f;
	const float bottom = mapChipField_->GetMapChipPositionByIndex(0, mapChipField_->GetNumVirtical() - 1).y - 2.0f;
	cameraController_->SetMovableArea({left, right, bottom, top});

	// 表示調整
	cameraController_->SetZoomDistance(12.5f);
	cameraController_->SetYOffset(2.2f);

	// 開始だけ左寄せ：右マージンを広げてスナップ
	cameraController_->SetFollowMargin({-3.0f, 7.0f, -2.0f, 2.0f});
	cameraController_->ForceSnap(); // ★ Initializeの代わりにこれ1回でOK

	 auto m = cameraController_->GetFollowMargin();
	auto area = cameraController_->GetMovableArea();
	const auto& wt = player_->GetWorldTransform();

	float desiredX = std::min(wt.translation_.x + m.right, area.right);
	camera_.translation_.x = desiredX;
	camera_.UpdateMatrix();

	// ここより左へは行かせない
	cameraController_->SetXMin(camera_.translation_.x);

	// タイマで元のマージンに戻す
	introMarginTimer_ = 1.0f;




	// その後プレイヤーに渡す
	player_->SetMapChipField(mapChipField_);

	// ★ ポーズ用オーバーレイ生成（黒・半透明）
	white = TextureManager::Load("white1x1.png");
	pauseOverlay_ = Sprite::Create(white, {0, 0}, {0, 0, 0, 0.45f});
	pauseOverlay_->SetSize({1280, 720});


	    // ポーズ用初期化
	pauseSelected_ = 0;     // 0:再開
	exitTo_ = ExitTo::None; // 終了先なし

	phase_ = Phase::kPlay;        

	wtLantern_.Initialize();

	fade_ = Sprite::Create(white, {0, 0}, {0, 0, 0, 1});
	fade_->SetSize({1280, 720});

	fadeT_ = 1.0f; // 最初は黒
	fadeDir_ = -1; // フェードイン開始
	phase_ = Phase::kFadeIn;

	// SPゲージ（1回だけ生成）
	const float gaugeW = 200.0f;
	const float gaugeH = 16.0f;
	const float margin = 18.0f;
	const float screenH = 720.0f;

	spGaugeBack_ = Sprite::Create(white, {margin, screenH - margin - gaugeH}, {0, 0, 0, 0.45f});
	spGaugeBack_->SetSize({gaugeW, gaugeH});

	spGaugeFill_ = Sprite::Create(white, {margin, screenH - margin - gaugeH}, {1.0f, 0.85f, 0.2f, 0.95f});
	spGaugeFill_->SetSize({0, gaugeH});

	// ライフ（1回だけ生成）
	texHeartOn_ = TextureManager::Load("heart_on.png");
	texHeartOff_ = TextureManager::Load("heart_off.png");

	const int maxHp = 3; // できれば Player から取得したい
	lifeOn_.clear();
	lifeOff_.clear();
	lifeOn_.reserve(maxHp);
	lifeOff_.reserve(maxHp);

	lifeIconSize_ = 64;
	x = (float)lifeMarginL_;
	y = (float)lifeMarginT_;
	for (int i = 0; i < maxHp; ++i) {
		auto on = Sprite::Create(texHeartOn_, {x, y}, {1, 1, 1, 1});
		auto off = Sprite::Create(texHeartOff_, {x, y}, {1, 1, 1, 0.55f});
		on->SetSize({(float)lifeIconSize_, (float)lifeIconSize_});
		off->SetSize({(float)lifeIconSize_, (float)lifeIconSize_});
		lifeOn_.push_back(on);
		lifeOff_.push_back(off);
		x += lifeIconSize_ + lifeIconGap_;
	}
}

void GameScene::Update() {

	#ifdef _DEBUG
	if (Input::GetInstance()->TriggerKey(DIK_C)) {
		// デバッグカメラの有効/無効を切り替える
		isDebugCameraActive = !isDebugCameraActive;
	}

	#endif 

	  const float dt = 1.0f / 60.0f;

	// フェード駆動
	if (fadeDir_ != 0) {
		fadeT_ += fadeDir_ * 2.5f * dt; // 0.4秒程度で全遷移
		fadeT_ = std::clamp(fadeT_, 0.0f, 1.0f);

		if (fadeDir_ < 0 && fadeT_ <= 0.0f) {
			// フェードイン完了
			fadeDir_ = 0;
			phase_ = Phase::kPlay;
		}
		if (fadeDir_ > 0 && fadeT_ >= 1.0f) {
			// フェードアウト完了 → 終了通知
			fadeDir_ = 0;
			finished_ = true;
			if (onExitComplete_)
				onExitComplete_(exitTo_);
		}
	}

	    // ★ Pでポーズ切替
	if (Input::GetInstance()->TriggerKey(DIK_P)) {
		paused_ = !paused_;
	}

    // ★ ポーズ中はゲーム進行を止め、メニュー入力だけ受け付ける
	if (paused_) {
		if (isDebugCameraActive) {
			debugCamera_->Update();
			camera_.matView = debugCamera_->GetViewMatrix();
			camera_.matProjection = debugCamera_->GetProjectionMatrix();
			camera_.TransferMatrix();
		} else {
			camera_.UpdateMatrix();
		}

		HandlePauseMenuInput(); // ★ ここでメニュー操作
		return;                 // それ以外の更新は止める
	}

	if (spGaugeFill_) {
		const float maxW = 200.0f;
		float w = std::clamp(spGauge_, 0.0f, 1.0f) * maxW;
		spGaugeFill_->SetSize({w, 16.0f});
	}


	switch (phase_) {
	case Phase::kFadeIn: {
		// 進行は止めつつ、見た目に必要な更新だけ
		    skydome_.Update();
		cameraController_->Update(); // カメラ行列更新

    // ★プレイヤーのWTだけ転送（動かさない）
		player_->SyncTransformOnly();

		// ★敵もWTだけ転送
		for (auto* e : enemies_) {
			if (!e)
				continue;
			e->SyncTransformOnly();
		}


		for (auto& line : worldTransformBlocks_) {
			for (auto* wt : line) {
				if (!wt) continue;
				UpdateWorldTransform(*wt); // ブロック行列を用意
				
			}
			
		}
		break;
		
	}

	case Phase::kPlay:
		UpdatePlayPhase();
		break;
	case Phase::kDeath:
		UpdateDeathPhase();
		break;
	}
	// ★ここで掃除
	CleanupDeadEnemies_();

}

void GameScene::Draw() {
	DirectXCommon* dx = DirectXCommon::GetInstance();



	// ===== 3Dパス（モデル）================================================
	Model::PreDraw(dx->GetCommandList());

	// プレイヤー
	if (phase_ == Phase::kPlay || phase_ == Phase::kFadeIn) {
		player_->Draw();
	}

	// 敵
	for (Enemy* enemy : enemies_) {
		if (enemy && !enemy->IsDead()) {
			enemy->Draw();
		}
	}

	if (phase_ == Phase::kDeath && deathParticles_) {
		deathParticles_->Draw();
		
	}

	// スパーク
	for (const auto& s : sparks_) {
		wtSpark_.translation_ = s.pos;
		wtSpark_.scale_ = {0.6f, 0.6f, 0.6f};
		UpdateWorldTransform(wtSpark_);
		particleModel_->Draw(wtSpark_, camera_);
	}

	// 提灯
	for (const auto& L : lanterns_) {
		float bob = std::sin(L.t * 6.0f) * 0.06f;
		wtLantern_.translation_ = {L.pos.x, L.pos.y + bob, L.pos.z};
		wtLantern_.scale_ = {0.5f, 0.5f, 0.5f};
		UpdateWorldTransform(wtLantern_);
		particleModel_->Draw(wtLantern_, camera_);
	}

	// 雷エフェクト
	for (auto& fx : thunderFX_) {
		wtThunderFX_.translation_ = fx.pos;
		wtThunderFX_.scale_ = {0.9f, 0.9f, 0.9f};
		UpdateWorldTransform(wtThunderFX_);
		particleModel_->Draw(wtThunderFX_, camera_);
	}


	// ブロック
	for (auto& line : worldTransformBlocks_) {
		for (WorldTransform* wt : line) {
			if (!wt)
				continue;
			UpdateWorldTransform(*wt);
			modelBlock_->Draw(*wt, camera_);
		}
	}

	// 自弾・敵弾
	// 自弾・敵弾
	if (phase_ == Phase::kPlay) {
		DrawPlayerBullets_(); // ★追加
		DrawRailgun_();       // ★追加（ビーム表示）
		DrawDanmakuBullets_();
		DrawEnemyBullets_();
	}


	// ★天球は一番最後に（ZWrite=false 推奨）
	skydome_.Draw();

	Model::PostDraw(); // ← これ必須！

	// ===== 2Dパス（スプライト）============================================
	Sprite::PreDraw(dx->GetCommandList(), Sprite::BlendMode::kNormal);

	DrawLifeUI_();  // ★← これを追加（ライフ左上）
	DrawStockUI_(); // SPゲージ（左下）
	DrawBossHPUI_();


	if (paused_ && pauseOverlay_) {
		pauseOverlay_->Draw();
	}
	if (fade_) {
		fade_->SetColor({0, 0, 0, std::clamp(fadeT_, 0.0f, 1.0f)});
		fade_->Draw();
	}

	Sprite::PostDraw();


}



// デストラクタ
GameScene::~GameScene() {
	// デバッグカメラの解放
	delete debugCamera_;
	// スプライトの解放
	delete playerModel_;
	delete modelSkydome_;
	// 自キャラの解放
	delete player_;
	// 敵の解放
	for (Enemy* enemy : enemies_) {
		delete enemy;
	}
	enemies_.clear();
	// パーティクルの解放
	delete deathParticles_;
	// マップチップフィールドの解放
	delete mapChipField_;
	// モデルブロックの解放
	delete modelBlock_;
	for (std::vector<WorldTransform*>& worldTransformBlockLine : worldTransformBlocks_) {
		for (WorldTransform* worldTransformBlock : worldTransformBlockLine) {
			delete worldTransformBlock;
		}
		//worldTransformBlockLine.clear();
	}
	worldTransformBlocks_.clear();
	// カメラコントローラーの解放
	delete cameraController_;
	delete enemyModel_;
	delete particleModel_;
	delete pauseOverlay_;
	delete spGaugeBack_;
	delete spGaugeFill_;
	spGaugeBack_ = spGaugeFill_ = nullptr;

	delete fade_; // 追加
	fade_ = nullptr;
}

void GameScene::GenerateBlocks() {
	// 要素数
	const uint32_t numBlockVirtical = mapChipField_->GetNumVirtical();
	const uint32_t numBlockHorizontal = mapChipField_->GetNumHorizontal();

	worldTransformBlocks_.resize(numBlockVirtical);
	for (uint32_t i = 0; i < numBlockVirtical; i++) {
		worldTransformBlocks_[i].resize(numBlockHorizontal);
	}

	for (uint32_t i = 0; i < numBlockVirtical; i++) {
		for (uint32_t j = 0; j < numBlockHorizontal; j++) {
			if (mapChipField_->GetMapChipTypeByIndex(j, i) == MapChipType::kBlock) {
				WorldTransform* worldTransform = new WorldTransform();
				worldTransform->Initialize();
				worldTransformBlocks_[i][j] = worldTransform;
				worldTransformBlocks_[i][j]->translation_ = mapChipField_->GetMapChipPositionByIndex(j, i);
			}
		}
	}
}

inline bool GameScene::IsCollisionAABB(const AABB& a, const AABB& b) {
	return (a.min.x <= b.max.x && a.max.x >= b.min.x) && (a.min.y <= b.max.y && a.max.y >= b.min.y) && (a.min.z <= b.max.z && a.max.z >= b.min.z);
}


void GameScene::CheckAllCollision() {
	// --- プレイヤー vs 敵（既存） ---
	AABB aabbPlayer = player_->GetAABB();
	for (Enemy* enemy : enemies_) {
		if (!enemy || enemy->IsDead())
			continue;
		AABB aabbEnemy = enemy->GetAABB();
		if (IsCollisionAABB(aabbPlayer, aabbEnemy)) {
			player_->OnCollision(enemy);
		}
	}


	// --- プレイヤー弾幕弾 vs 敵 ---
	auto circleRectHit = [](const Vector3& c, float r, const AABB& a) {
		float cx = std::clamp(c.x, a.min.x, a.max.x);
		float cy = std::clamp(c.y, a.min.y, a.max.y);
		float dx = c.x - cx, dy = c.y - cy;
		return (dx * dx + dy * dy) <= (r * r);
	};

	for (auto& db : danmakuBullets_) {
		if (db.life <= 0.0f)
			continue;
		for (Enemy* e : enemies_) {
			if (!e)
				continue;
			AABB ea = e->GetAABB();
			if (circleRectHit(db.pos, db.r, ea)) {
				e->ApplyDamage(1);                        // ヒットで1ダメ（調整可）
				SpawnExplosion_(db.pos, 8, 0.20f, 0.25f); // ちょい火花
				AddSP_(kSPGainDanmakuHit_);
				db.life = -1.0f;                          // 弾は消える（貫通させたければ消さない）
				break;
			}
		}
	}

	// --- プレイヤー通常弾 vs 敵 ---
	for (auto& pb : playerBullets_) {
		if (pb.life <= 0.0f) {
			continue;
		}

		for (Enemy* e : enemies_) {
			if (!e || e->IsDead()) {
				continue;
			}

			AABB ea = e->GetAABB();

			// 円(pb) vs AABB(e)
			float cx = std::clamp(pb.pos.x, ea.min.x, ea.max.x);
			float cy = std::clamp(pb.pos.y, ea.min.y, ea.max.y);
			float dx = pb.pos.x - cx;
			float dy = pb.pos.y - cy;

			if ((dx * dx + dy * dy) <= (pb.r * pb.r)) {
				e->ApplyDamage(pb.damage);

				SpawnExplosion_(pb.pos, 10, 0.16f, 0.22f);
				AddSP_(kSPGainPerDamage_); // あるなら。無いならこの行消す

				pb.life = -1.0f; // 弾を消す（貫通させたいなら消さない）
				break;           // 1発で1体だけ当てる
			}
		}
	}


	// ★レールガンの当たり（発射中だけ）
	CheckRailgunHit_();
}



void GameScene::UpdatePlayPhase() {


	// ★ クリア条件：敵が全滅したらクリア
	if (bossSpawned_ && enemies_.empty()) {
		if (fadeDir_ == 0) { // 多重起動ガード
			resultKind_ = ResultScene::Kind::Clear;
			RequestExit(ExitTo::Result); // ← これでフェードアウト開始
		}
		return;
	}

	// UpdatePlayPhase() の先頭付近
	auto* in = Input::GetInstance();
	const float dt = 1.0f / 60.0f;

	KamataEngine::Vector3 p = player_->GetWorldPosition();

	// 例：Shiftでロック、Zでタグ追加（好きなキーに変えてOK）
	if (in->PushKey(DIK_LSHIFT)) {
		// ロック対象更新（毎フレーム取り直し）
		lockOn_ = FindNearestEnemy_(p, lockRadius_);
	} else {
		lockOn_ = nullptr;
	}

	// タグ追加（トリガー）
	if (lockOn_ && in->TriggerKey(DIK_Z)) {
		lockOn_->AddTag(1);

		// 見た目（任意）
		SpawnExplosion_(lockOn_->GetWorldPosition(), 6, 0.12f, 0.18f);
	}


	// 天球の更新
	skydome_.Update();
	// プレイヤーの更新
	player_->Update();

	// ★追加：プレイヤーが立てた「撃ちたい」要求を回収して弾を出す
	HandlePlayerAttackRequest_(dt);

	// ★追加：自弾とレールガン更新
	UpdatePlayerBullets_(dt);
	UpdateRailgun_(dt);

if (cameraController_ && cameraController_->IsXLocked()) {
		// プレイヤーZとカメラZの距離
		float playerZ = player_->GetWorldPosition().z;
		float camZ = camera_.translation_.z;
		float dist = std::abs(playerZ - camZ);

		// --- 射影行列から tan(fovY/2) と アスペクト比 を復元 ---
		// DirectX の透視射影:  m00 = 1 / (aspect * tan(fov/2)),  m11 = 1 / tan(fov/2)
		const auto& P = camera_.matProjection; // ← あなたの型に合わせて
		float m00 = P.m[0][0];
		float m11 = P.m[1][1];

		float tanHalfFovY = (m11 != 0.0f) ? (1.0f / m11) : 0.0f;
		float aspect = (m00 != 0.0f) ? (m11 / m00) : 1.7777778f; // 予備で16:9

		float halfH = dist * tanHalfFovY; // 画面半高(ワールド)
		float halfW = halfH * aspect;     // 画面半幅(ワールド)

		// 画面端からの余白（好みで）
		const float padL = 0.6f;
		const float padR = 0.6f;

		float camX = camera_.translation_.x;
		float minX = camX - halfW + padL;
		float maxX = camX + halfW - padR;

		auto& wt = const_cast<WorldTransform&>(player_->GetWorldTransform());
		//float before = wt.translation_.x;
		wt.translation_.x = std::clamp(wt.translation_.x, minX, maxX);

		// 押し戻した時に横速度を消したい場合（APIがあれば）
		// if (before != wt.translation_.x) { player_->ZeroXVelocity(); }
	}



	superCD_ = std::max(0.0f, superCD_ - 1.0f / 60.0f);


	    // ★ 追加：道中でイベントEから敵を出す
	SpawnAheadEnemies_();

	// 敵の更新
	for (Enemy* enemy : enemies_) {
		if (enemy) {
			enemy->Update();
		}
	}
	// カメラコントローラの更新
	cameraController_->Update();

		auto area = cameraController_->GetMovableArea();
		const float eps = 1e-3f;
		bool camAtLeft = (camera_.translation_.x <= area.left + eps);

		if (camAtLeft || cameraController_->IsXLocked()) {
		    // 射影から画面半幅を復元
		    const auto& P = camera_.matProjection;
		    float m00 = P.m[0][0], m11 = P.m[1][1];
		    float tanHalfFovY = (m11 != 0.0f) ? (1.0f / m11) : 0.0f;
		    float aspect = (m00 != 0.0f) ? (m11 / m00) : (16.0f / 9.0f);

		    float dist = std::abs(player_->GetWorldPosition().z - camera_.translation_.z);
		    float halfH = dist * tanHalfFovY;
		    float halfW = halfH * aspect;

		    // 画面左の内側に少し余白
		    const float padL = 0.6f;
		    float minX = camera_.translation_.x - halfW + padL;

		    auto& wt = const_cast<WorldTransform&>(player_->GetWorldTransform());
		    if (wt.translation_.x < minX) {
			    wt.translation_.x = minX;
		    }
	    }

	// カメラの処理
	if (isDebugCameraActive) {
		debugCamera_->Update();
		camera_.matView = debugCamera_->GetViewMatrix();
		camera_.matProjection = debugCamera_->GetProjectionMatrix();
		// ビュープロジェクション行列の転送
		camera_.TransferMatrix();
	} else {
		// ビュープロジェクション行列の転送と更新
		camera_.UpdateMatrix();
	}


	// ブロックの更新
	for (std::vector<WorldTransform*>& worldTransformBlockLine : worldTransformBlocks_) {
		for (WorldTransform* worldTransformBlock : worldTransformBlockLine) {
			if (!worldTransformBlock) {
				continue; // nullptrチェック
			}
			// アフィン変換行列の作成

			UpdateWorldTransform(*worldTransformBlock);
		}
	}

	UpdateEnemyBullets_(1.0f / 60.0f);
	UpdateDanmakuBullets_(1.0f / 60.0f); // ← 追加
	TickThunder_(dt);


	// 全ての当たり判定の更新
	CheckAllCollision();

	
	    // ★ 追加：ゲート到達でボス導入
	CheckBossGateAndSpawnBoss_();

// スパーク更新
	for (auto& s : sparks_) {
		s.pos.x += s.vel.x;
		s.pos.y += s.vel.y;
		s.pos.z += s.vel.z;

		// 減衰弱めに
		s.vel.x *= 0.98f;
		s.vel.y *= 0.98f;
		s.vel.z *= 0.98f;

		s.life -= 1.0f / 60.0f;
		s.pos.z = 0.0f;
	}


	sparks_.erase(std::remove_if(sparks_.begin(), sparks_.end(), [](const Spark& sp) { return sp.life <= 0.0f; }), sparks_.end());

	{
		for (auto& L : lanterns_) {
			L.t += dt;
			L.life -= dt;
			// ふわふわ揺れ（見た目だけ。実座標は変えず描画時にオフセットでもOK）
		}
		lanterns_.erase(std::remove_if(lanterns_.begin(), lanterns_.end(), [](const Lantern& L) { return L.life <= 0.0f; }), lanterns_.end());
	}

	for (auto& fx : thunderFX_)
		fx.life -= dt;
	thunderFX_.erase(std::remove_if(thunderFX_.begin(), thunderFX_.end(), [](const ThunderFX& a) { return a.life <= 0.0f; }), thunderFX_.end());


	// UpdatePlayPhase() の最後の方に
	introMarginTimer_ = std::max(0.0f, introMarginTimer_ - (1.0f / 60.0f));
	if (introMarginTimer_ == 0.0f) {
		// 一度だけ戻す（戻したらもう実行しない工夫を）
		cameraController_->SetFollowMargin({-3.0f, 3.0f, -2.0f, 2.0f});
		introMarginTimer_ = -1.0f; // 無効化
	}


	//	フェーズ切り替え
	ChangePhase();
}

void GameScene::UpdateDeathPhase() {
	// 天球の更新
	skydome_.Update();
	// 敵の更新
	for (Enemy* enemy : enemies_) {
		if (enemy) {
			enemy->Update();
		}
	}
	// 死亡演出用の処理のみ
	if (deathParticles_) {
		deathParticles_->Update();
	}
	// カメラの処理
	if (isDebugCameraActive) {
		debugCamera_->Update();
		camera_.matView = debugCamera_->GetViewMatrix();
		camera_.matProjection = debugCamera_->GetProjectionMatrix();
		// ビュープロジェクション行列の転送
		camera_.TransferMatrix();
	} else {
		// ビュープロジェクション行列の転送と更新
		camera_.UpdateMatrix();
	}
	// ブロックの更新
	for (std::vector<WorldTransform*>& worldTransformBlockLine : worldTransformBlocks_) {
		for (WorldTransform* worldTransformBlock : worldTransformBlockLine) {
			if (!worldTransformBlock) {
				continue; // nullptrチェック
			}
			// アフィン変換行列の作成

			UpdateWorldTransform(*worldTransformBlock);
		}
	}

if (deathParticles_ && deathParticles_->IsFinished()) {
		if (fadeDir_ == 0) {
			resultKind_ = ResultScene::Kind::GameOver;
			RequestExit(ExitTo::Result);
		}
	}



}

void GameScene::ChangePhase() {
	switch (phase_) { 
	case Phase::kPlay:
		// プレイヤーが死亡したらフェーズ切り替え
		if (player_->IsDead()) {
			// フェーズをDeathに変更
			phase_ = Phase::kDeath;

			// デスパーティクルの発生位置 = プレイヤーの位置
			const Vector3& deathParticlesPosition = player_->GetWorldPosition();

			// デスパーティクルを再初期化（再生成）
			if (deathParticles_) {
				delete deathParticles_;
				deathParticles_ = nullptr;
			}
			deathParticles_ = new DeathParticles();
			deathParticles_->Initialize(particleModel_, &camera_, deathParticlesPosition);
		}

		break;
	case Phase::kDeath:
		break;
	}

}

void GameScene::SpawnExplosion_(const KamataEngine::Vector3& center, int num, float speed, float lifeSec) {


	const float zOffset = -0.2f;
	for (int i = 0; i < num; ++i) {
		float ang = (2.0f * 3.14159265f / num) * i;
		Spark s;
		s.pos = {center.x, center.y, center.z + zOffset};
		s.vel = {std::cos(ang) * speed, std::sin(ang) * speed, 0.0f};
		s.life = lifeSec;
		sparks_.push_back(s);
	}
}

void GameScene::HandlePauseMenuInput() {
	auto* in = Input::GetInstance();

	// 上下キーで項目移動（トリガー入力）
	if (in->TriggerKey(DIK_UP)) {
		pauseSelected_ = (pauseSelected_ + kPauseItems - 1) % kPauseItems;
	}
	if (in->TriggerKey(DIK_DOWN)) {
		pauseSelected_ = (pauseSelected_ + 1) % kPauseItems;
	}

	// HandlePauseMenuInput()
	if (in->TriggerKey(DIK_RETURN) || in->TriggerKey(DIK_SPACE)) {
		switch (pauseSelected_) {
		case 0: // 再開
			paused_ = false;
			break;
		case 1:                             // リトライ
			RequestExit(ExitTo::RetryGame); // ← これに置換
			break;
		case 2:                         // タイトル
			RequestExit(ExitTo::Title); // ← これに置換
			break;
		}
	}


	// Esc で即再開（任意）
	if (in->TriggerKey(DIK_ESCAPE)) {
		paused_ = false;
	}
}

void GameScene::SpawnAheadEnemies_() {
	if (bossSpawned_)
		return;

	uint32_t pCol = mapChipField_->GetMapChipIndexSetByPosition(player_->GetWorldPosition()).xIndex;
	uint32_t maxX = std::min(pCol + spawnLookAhead_, mapChipField_->GetNumHorizontal() - 1);

	for (uint32_t x = pCol; x <= maxX; ++x) {

		auto spotsE = mapChipField_->GetEventsInColumn(x, EventChipType::kEnemy);
		for (auto [ex, ey] : spotsE) {

			// ① 種別取得 → ② イベント消費
			uint8_t v = mapChipField_->GetEnemyVariant(ex, ey);
			mapChipField_->ConsumeEvent(ex, ey);

			Vector3 pos = mapChipField_->GetMapChipPositionByIndex(ex, ey);

			// ③ 種別決定
			Enemy::EnemyKind kind = Enemy::EnemyKind::Walker;
			if (v == 1)
				kind = Enemy::EnemyKind::Hopper;
			else if (v == 2)
				kind = Enemy::EnemyKind::Shooter;

			Enemy* e = new Enemy();
			e->Initialize(enemyModel_, &camera_, pos);
			e->SetMap(mapChipField_);
			e->SetTarget(player_);
			e->SetKind(kind);

		// GameScene::SpawnAheadEnemies_() の Shooter 用コールバック
			if (kind == Enemy::EnemyKind::Shooter) {
				e->SetOnShootCallback([this](const Vector3& p, const Vector3& dir, float sp) { SpawnEnemyBullet_(p, dir, sp); });
			}


			// SpawnAheadEnemies_() の e->SetOnKilledCallback(...) を下記に置換
			e->SetOnKilledCallback([this](const Vector3& p) {
				SpawnExplosion_(p, 20, 0.5f, 0.5f);
				// ※ アイテム生成なし
			});


			enemies_.push_back(e);
		}

		// 提灯（演出）
		auto spotsL = mapChipField_->GetEventsInColumn(x, EventChipType::kLanternRow);
		if (!spotsL.empty()) {
			for (auto [lx, ly] : spotsL) {
				mapChipField_->ConsumeEvent(lx, ly);
				lanterns_.push_back(Lantern{mapChipField_->GetMapChipPositionByIndex(lx, ly), 3.0f, 0.0f});
			}
		}
	}
}




void GameScene::CheckBossGateAndSpawnBoss_() {
	if (bossSpawned_ || bossGateX_ == UINT32_MAX)
		return;

	uint32_t pCol = mapChipField_->GetMapChipIndexSetByPosition(player_->GetWorldPosition()).xIndex;
	if (pCol >= bossGateX_) {
		// カメラ右端をゲート手前に固定
		float lockX = mapChipField_->GetMapChipPositionByIndex(std::max(1u, bossGateX_ - 1), 0).x;
		cameraController_->SetXMax(lockX);

		// …Bスポーンは今のままでOK…
		for (uint32_t x = bossGateX_; x < mapChipField_->GetNumHorizontal(); ++x) {
			auto bs = mapChipField_->GetEventsInColumn(x, EventChipType::kBossSpawn);
			if (!bs.empty()) {
				auto [bx, by] = bs.front();
				mapChipField_->ConsumeEvent(bx, by);
				Vector3 pos = mapChipField_->GetMapChipPositionByIndex(bx, by);
				Enemy* boss = new Enemy();
				boss->Initialize(enemyModel_, &camera_, pos);
				boss->SetMap(mapChipField_); // ★忘れずに
				boss->SetTarget(player_); 
				boss->SetOnKilledCallback([this](const Vector3& pos) {
					SpawnExplosion_(pos, 64, 0.9f, 1.0f);
					Pickup p;
					p.pos = pos;
					pickups_.push_back(p);
				});
				enemies_.push_back(boss);
				bossEnemy_ = boss;
				bossSpawned_ = true;

				boss->SetBoss(true, 1.8f);

				// ★登場シェイク（ここで1回だけ）
				if (cameraController_) {
					cameraController_->AddHitstop(0.12f);
					cameraController_->AddShake(0.35f, 0.55f);
				}
				SpawnExplosion_(pos, 80, 1.2f, 0.8f); // 任意

				// いまのカメラ位置で水平固定（左右に動かない）
				cameraController_->LockX(camera_.translation_.x);

				// 雑魚全消し（ボス以外）
				CullNonBossEnemies_();

				// ★ ここまで追加

				break;
			}
		}
	}
}

void GameScene::SpawnEnemyBullet_(const Vector3& p, const Vector3& dir, float sp) {
	EnemyBullet b;
	b.pos = p;

	// dir を正規化して速度に反映（速度は “フレーム単位” 想定）
	float n = std::sqrt(dir.x * dir.x + dir.y * dir.y);
	Vector3 nd = (n > 1e-6f) ? Vector3{dir.x / n, dir.y / n, 0} : Vector3{1, 0, 0};
	b.vel = {nd.x * sp, nd.y * sp, 0};

	b.r = 0.20f;
	b.life = 3.0f; // 3秒で消滅

	enemyBullets_.push_back(b);
}

void GameScene::UpdateEnemyBullets_(float dt) {
	auto circleRectHit = [](const Vector3& c, float r, const AABB& a) {
		float cx = std::clamp(c.x, a.min.x, a.max.x);
		float cy = std::clamp(c.y, a.min.y, a.max.y);
		float dx = c.x - cx, dy = c.y - cy;
		return (dx * dx + dy * dy) <= (r * r);
	};

	for (auto& b : enemyBullets_) {
		// 移動（速度はフレーム単位なら dt は不要。もし秒単位にしたければ *dt）
		b.pos.x += b.vel.x;
		b.pos.y += b.vel.y;
		b.life -= dt;

		// マップ衝突：ブロックに入ったら消す
		auto is = mapChipField_->GetMapChipIndexSetByPosition(b.pos);
		if (mapChipField_->SafeGet(is.xIndex, is.yIndex) == MapChipType::kBlock) {
			SpawnExplosion_(b.pos, 8, 0.12f, 0.25f);
			b.life = -1.0f; // kill
			continue;
		}

		// プレイヤー衝突
		AABB pa = player_->GetAABB();
		if (circleRectHit(b.pos, b.r, pa)) {
			// ここでプレイヤーにダメージ
			// 手元の Player にダメージAPIがある想定（なければ Kill() 等に差し替え）
			player_->ApplyDamage(1, &b.pos);

			cameraController_->AddHitstop(0.03f);
			cameraController_->AddShake(0.05f, 0.10f);
			SpawnExplosion_(b.pos, 10, 0.14f, 0.28f);
			b.life = -1.0f; // kill
			continue;
		}
	}

	// 消滅処理
	enemyBullets_.erase(std::remove_if(enemyBullets_.begin(), enemyBullets_.end(), [](const EnemyBullet& b) { return b.life <= 0.0f; }), enemyBullets_.end());
}

void GameScene::DrawEnemyBullets_() {
	for (const auto& b : enemyBullets_) {
		wtEnemyBullet_.translation_ = b.pos;
		wtEnemyBullet_.scale_ = {0.35f, 0.35f, 0.35f}; // 見た目のサイズ
		UpdateWorldTransform(wtEnemyBullet_);
		// 小さな球/パーティクルモデルでOK（particleModel_を流用）
		particleModel_->Draw(wtEnemyBullet_, camera_);
	}
}

void GameScene::AddSP_(float v) { spGauge_ = std::clamp(spGauge_ + v, 0.0f, 1.0f); }


void GameScene::DrawStockUI_() {
	if (!spGaugeBack_ || !spGaugeFill_)
		return;

	// 背景
	spGaugeBack_->Draw();

	// 中身（横幅をゲージ比率でスケール）
	const float maxW = 200.0f;
	float w = std::clamp(spGauge_, 0.0f, 1.0f) * maxW;
	spGaugeFill_->SetSize({w, 16});
	spGaugeFill_->Draw();
}

void GameScene::CleanupDeadEnemies_() {

	// ★ lockOn_ が死んだ敵を指してたら外す
	if (lockOn_ && lockOn_->IsDead()) {
		lockOn_ = nullptr;
	}
	if (bossEnemy_ && bossEnemy_->IsDead()) {
		bossEnemy_ = nullptr;
	}

	for (auto it = enemies_.begin(); it != enemies_.end();) {
		Enemy* e = *it;
		if (!e || e->IsDead()) {
			delete e;
			it = enemies_.erase(it);
		} else {
			++it;
		}
	}
}



void GameScene::RequestExit(ExitTo to) {
	if (fadeDir_ > 0)
		return; // 既に遷移中
	exitTo_ = to;
	pendingExit_ = to;
	fadeDir_ = +1; // フェードアウト開始
	if (onExitBegin_)
		onExitBegin_(to);
}

void GameScene::CullNonBossEnemies_() {
	for (auto it = enemies_.begin(); it != enemies_.end();) {
		Enemy* e = *it;
		if (!e) {
			it = enemies_.erase(it);
			continue;
		}
		if (e == bossEnemy_) {
			++it;
			continue;
		}         // ボスは残す
		delete e; // 雑魚は消す
		it = enemies_.erase(it);
	}
}

void GameScene::GetCameraWorldRect_(float z, float& left, float& right, float& bottom, float& top) {
	const auto& P = camera_.matProjection;
	float m00 = P.m[0][0], m11 = P.m[1][1];
	float tanHalfFovY = (m11 != 0.0f) ? (1.0f / m11) : 0.0f;
	float aspect = (m00 != 0.0f) ? (m11 / m00) : (16.0f / 9.0f);

	float dist = std::abs(z - camera_.translation_.z);
	float halfH = dist * tanHalfFovY;
	float halfW = halfH * aspect;

	left = camera_.translation_.x - halfW;
	right = camera_.translation_.x + halfW;
	bottom = camera_.translation_.y - halfH;
	top = camera_.translation_.y + halfH;
}

// 全方位に大量生成（2リング）
void GameScene::ActivateDanmakuSuper_() {
	Vector3 c = player_->GetWorldPosition();
	SpawnDanmaku_(/*num=*/30, /*spd=*/0.28f, /*bounces=*/3, /*life=*/6.0f);
	SpawnDanmaku_(/*num=*/30, /*spd=*/0.22f, /*bounces=*/3, /*life=*/6.0f);
	SpawnExplosion_(c, 64, 0.9f, 0.6f);
}

// GameScene::SpawnDanmaku_()
// GameScene::SpawnDanmaku_()
void GameScene::SpawnDanmaku_(int num, float spd, int bounces, float life) {
	static constexpr float kDanmakuZBias = -0.25f; // 手前（符号は環境で ± 入れ替え可）

	const float twoPi = 6.28318530718f;
	Vector3 c = player_->GetWorldPosition();

	for (int i = 0; i < num; ++i) {
		float ang = twoPi * (float)i / (float)num;
		DanmakuBullet b{};
		b.pos = c;
		b.pos.z += kDanmakuZBias; // ★ここで“手前”へ
		b.vel = {std::cos(ang) * spd, std::sin(ang) * spd, 0.0f};
		b.r = 0.22f;
		b.life = life;
		b.bounces = bounces;
		danmakuBullets_.push_back(b);
	}
}



void GameScene::UpdateDanmakuBullets_(float dt) {
	if (danmakuBullets_.empty())
		return;

	// 全弾同じZを想定（Spawnで固定済み）
	float l, r, btm, top;
	GetCameraWorldRect_(danmakuBullets_.front().pos.z, l, r, btm, top);

	auto circleRectHit = [](const Vector3& c, float rr, const AABB& a) {
		float cx = std::clamp(c.x, a.min.x, a.max.x);
		float cy = std::clamp(c.y, a.min.y, a.max.y);
		float dx = c.x - cx, dy = c.y - cy;
		return (dx * dx + dy * dy) <= (rr * rr);
	};

	// 1セル貫通対策：軸ごとに「衝突→押し戻し→反転」を行う
	auto reflectWithBlocksAxis = [&](DanmakuBullet& b, float testX, float testY, bool axisX) -> bool {
		Vector3 c{testX, testY, b.pos.z};
		auto is = mapChipField_->GetMapChipIndexSetByPosition(c);

		const int W = (int)mapChipField_->GetNumHorizontal();
		const int H = (int)mapChipField_->GetNumVirtical();
		const int cx = std::clamp((int)is.xIndex, 0, W - 1);
		const int cy = std::clamp((int)is.yIndex, 0, H - 1);

		// 近傍チェック（3x3）
		const int ix0 = std::max(0, cx - 1), ix1 = std::min(W - 1, cx + 1);
		const int iy0 = std::max(0, cy - 1), iy1 = std::min(H - 1, cy + 1);

		const float eps = 0.001f;

		for (int iy = iy0; iy <= iy1; ++iy) {
			for (int ix = ix0; ix <= ix1; ++ix) {
				if (mapChipField_->SafeGet(ix, iy) != MapChipType::kBlock)
					continue;

				auto rc = mapChipField_->GetRectByIndex(ix, iy);
				AABB a{
				    {rc.left,  rc.bottom, -1.0f},
                    {rc.right, rc.top,    1.0f }
                };
				if (!circleRectHit(c, b.r, a))
					continue;

				if (axisX) {
					if (b.vel.x > 0)
						b.pos.x = rc.left - b.r - eps;
					else
						b.pos.x = rc.right + b.r + eps;
					b.vel.x = -b.vel.x;
				} else {
					if (b.vel.y > 0)
						b.pos.y = rc.bottom - b.r - eps;
					else
						b.pos.y = rc.top + b.r + eps;
					b.vel.y = -b.vel.y;
				}
				if (b.bounces > 0)
					--b.bounces;
				return true;
			}
		}
		return false;
	};

	for (auto& b : danmakuBullets_) {
		b.life -= dt;
		if (b.life <= 0.0f)
			continue;

		bool bounced = false;

		// --- X軸 ---
		float nx = b.pos.x + b.vel.x;
		if (reflectWithBlocksAxis(b, nx, b.pos.y, /*axisX=*/true)) {
			bounced = true;
		} else {
			b.pos.x = nx;
			// 画面端
			if (b.pos.x - b.r <= l) {
				b.pos.x = l + b.r;
				b.vel.x = -b.vel.x;
				bounced = true;
			} else if (b.pos.x + b.r >= r) {
				b.pos.x = r - b.r;
				b.vel.x = -b.vel.x;
				bounced = true;
			}
		}

		// --- Y軸 ---
		float ny = b.pos.y + b.vel.y;
		if (reflectWithBlocksAxis(b, b.pos.x, ny, /*axisX=*/false)) {
			bounced = true;
		} else {
			b.pos.y = ny;
			// 画面端
			if (b.pos.y - b.r <= btm) {
				b.pos.y = btm + b.r;
				b.vel.y = -b.vel.y;
				bounced = true;
			} else if (b.pos.y + b.r >= top) {
				b.pos.y = top - b.r;
				b.vel.y = -b.vel.y;
				bounced = true;
			}
		}

		// 跳ね返り回数を使い切ったら静かに消す
		if (bounced && b.bounces == 0) {
			b.life = -1.0f;
		}
	}

	// 後始末
	danmakuBullets_.erase(std::remove_if(danmakuBullets_.begin(), danmakuBullets_.end(), [](const DanmakuBullet& b) { return b.life <= 0.0f; }), danmakuBullets_.end());
}
void GameScene::DrawDanmakuBullets_() {
	for (const auto& b : danmakuBullets_) {
		if (b.life <= 0.0f)
			continue;
		wtDanmaku_.translation_ = b.pos; // ★Zは触らない
		float s = std::max(0.28f, b.r * 1.25f);
		wtDanmaku_.scale_ = {s, s, s};
		UpdateWorldTransform(wtDanmaku_);
		particleModel_->Draw(wtDanmaku_, camera_);
	}
}

void GameScene::DrawLifeUI_() {
	if (lifeOn_.empty())
		return;
	const int hp = std::max(0, player_ ? player_->GetHP() : 0);
	// 空（オフ）を並べる
	for (auto* s : lifeOff_)
		s->Draw();
	// 残HPぶんだけ上から点灯
	for (int i = 0; i < hp && i < (int)lifeOn_.size(); ++i)
		lifeOn_[i]->Draw();
}

Enemy* GameScene::FindNearestEnemy_(const Vector3& from, float radius) {
	Enemy* best = nullptr;
	float bestD2 = radius * radius;

	const int face = player_->GetFacingDir(); // +1/-1 みたいなのがあれば
	for (Enemy* e : enemies_) {
		if (!e || e->IsDead())
			continue;

		auto p = e->GetWorldPosition();
		float dx = p.x - from.x;
		float dy = p.y - from.y;

		// ★前方向だけ（無いならこのifは消してOK）
		if (face > 0 && dx < 0)
			continue;
		if (face < 0 && dx > 0)
			continue;

		float d2 = dx * dx + dy * dy;
		if (d2 < bestD2) {
			bestD2 = d2;
			best = e;
		}
	}
	return best;
}


void GameScene::TickThunder_(float dt) {
	thunderCD_ = std::max(0.0f, thunderCD_ - dt);
	if (thunderCD_ > 0.0f)
		return;

	// タグ持ちの敵を優先（ロック中ならロック優先）
	Enemy* target = nullptr;

	if (lockOn_ && lockOn_->HasTags()) {
		target = lockOn_;
	} else {
		// タグ持ちの敵を近い順に探す
		KamataEngine::Vector3 p = player_->GetWorldPosition();
		float bestD2 = 1e9f;
		for (Enemy* e : enemies_) {
			if (!e || e->IsDead())
				continue;
			if (!e->HasTags())
				continue;
			auto ep = e->GetWorldPosition();
			float dx = ep.x - p.x, dy = ep.y - p.y;
			float d2 = dx * dx + dy * dy;
			if (d2 < bestD2) {
				bestD2 = d2;
				target = e;
			}
		}
	}

	if (!target)
		return;

	// 雷撃1ヒット
	target->ApplyDamage(thunderDamage_);

	// タグがあるほど多段にしたいなら：タグ数に応じて“ヒット回数”管理もできる
	// まずは最小：ダメージだけ

	// 演出（任意）
	thunderFX_.push_back({target->GetWorldPosition(), 0.15f});
	SpawnExplosion_(target->GetWorldPosition(), 10, 0.16f, 0.20f);

	thunderCD_ = thunderInterval_;
}

//==============================
//  プレイヤー攻撃要求（Playerが入力を持つ前提）
//==============================
void GameScene::HandlePlayerAttackRequest_(float dt) {
	(void)dt;

auto req = player_->ConsumeNormalShotRequestEx();
	if (req.fire) {
		int face = player_->GetFacingDir(); // +1 / -1
		Vector3 p = player_->GetWorldPosition();
		p.x += 0.7f * (float)face;
		p.y += 0.2f;

		SpawnPlayerBulletScaled_(p, face, req.charge01);
	}



	// ここは Player 側の API に合わせて呼び分ける
	// 推奨：Consume方式（取り出したら内部フラグをfalseに戻す）
	if (player_->ConsumeLaserRequest()) {
		int face = player_->GetFacingDir(); // +1 or -1
		Vector3 p = player_->GetWorldPosition();
		// 口元/銃口っぽく少し前に出す
		p.x += 0.7f * (float)face;
		p.y += 0.2f;
		SpawnPlayerBullet_(p, face);
	}

	if (player_->ConsumeRailgunRequest()) {
		int face = player_->GetFacingDir();
		Vector3 p = player_->GetWorldPosition();
		p.x += 0.8f * (float)face;
		p.y += 0.15f;
		ActivateRailgun_(p, face);
	}
}

//==============================
//  プレイヤー通常弾
//==============================
void GameScene::SpawnPlayerBullet_(const Vector3& p, int facingSign) {
	PlayerBullet b;
	b.pos = p;
	b.pos.z += -0.2f;                                // 手前に寄せたいなら
	b.vel = {0.55f * (float)facingSign, 0.0f, 0.0f}; // “フレーム単位”速度（敵弾と同じ流儀）
	b.r = 0.18f;
	b.life = 1.3f;
	b.damage = 1;

	playerBullets_.push_back(b);
}

void GameScene::UpdatePlayerBullets_(float dt) {
	for (auto& b : playerBullets_) {
		if (b.life <= 0.0f)
			continue;

		b.pos.x += b.vel.x;
		b.pos.y += b.vel.y;
		b.life -= dt;

		// マップ衝突：ブロックに入ったら消す
		auto is = mapChipField_->GetMapChipIndexSetByPosition(b.pos);
		if (mapChipField_->SafeGet(is.xIndex, is.yIndex) == MapChipType::kBlock) {
			SpawnExplosion_(b.pos, 8, 0.12f, 0.22f);
			b.life = -1.0f;
			continue;
		}

		// 画面外（任意）
		float l, r, btm, top;
		GetCameraWorldRect_(b.pos.z, l, r, btm, top);
		if (b.pos.x < l - 2.0f || b.pos.x > r + 2.0f || b.pos.y < btm - 2.0f || b.pos.y > top + 2.0f) {
			b.life = -1.0f;
		}
	}

	playerBullets_.erase(std::remove_if(playerBullets_.begin(), playerBullets_.end(), [](const PlayerBullet& b) { return b.life <= 0.0f; }), playerBullets_.end());
}

void GameScene::DrawPlayerBullets_() {
	for (const auto& b : playerBullets_) {
		if (b.life <= 0.0f)
			continue;

		wtPlayerBullet_.translation_ = b.pos;

		// ★見た目サイズを当たり半径に連動
		float s = std::max(0.20f, b.r * 1.25f); // 係数は好みで調整
		wtPlayerBullet_.scale_ = {s, s, s};

		UpdateWorldTransform(wtPlayerBullet_);
		particleModel_->Draw(wtPlayerBullet_, camera_);
	}
}


//==============================
//  レールガン（簡易ビーム）
//==============================
void GameScene::ActivateRailgun_(const Vector3& origin, int facingSign) {
	// すでに出てたら上書き
	railgun_.active = true;
	railgun_.t = 0.0f;
	railgun_.origin = origin;
	railgun_.dir = (facingSign >= 0) ? +1 : -1;

	// 調整値
	railgun_.duration = 0.18f;
	railgun_.length = 18.0f;
	railgun_.thickness = 0.22f;
	railgun_.damage = 3;

	// 演出
	SpawnExplosion_(origin, 18, 0.22f, 0.25f);
}

void GameScene::UpdateRailgun_(float dt) {
	if (!railgun_.active)
		return;

	railgun_.t += dt;
	if (railgun_.t >= railgun_.duration) {
		railgun_.active = false;
	}
}

void GameScene::DrawRailgun_() {
	if (!railgun_.active)
		return;

	// “ビームを細長いモデルで描く”代わりに、particleModel_ を細長スケールで描く簡易版
	Vector3 mid = railgun_.origin;
	mid.x += 0.5f * railgun_.length * (float)railgun_.dir;

	wtDanmaku_.translation_ = {mid.x, mid.y, railgun_.origin.z};
	wtDanmaku_.scale_ = {railgun_.length, railgun_.thickness, railgun_.thickness};
	UpdateWorldTransform(wtDanmaku_);
	particleModel_->Draw(wtDanmaku_, camera_);
}

void GameScene::CheckRailgunHit_() {
	if (!railgun_.active)
		return;

	// ビームを “太い線分（AABB）” として当たり判定
	float x0 = railgun_.origin.x;
	float x1 = railgun_.origin.x + railgun_.length * (float)railgun_.dir;
	float left = std::min(x0, x1);
	float right = std::max(x0, x1);

	AABB beam;
	beam.min = {left, railgun_.origin.y - railgun_.thickness, -1.0f};
	beam.max = {right, railgun_.origin.y + railgun_.thickness, 1.0f};

	for (Enemy* e : enemies_) {
		if (!e || e->IsDead())
			continue;

		AABB ea = e->GetAABB();
		if (IsCollisionAABB(beam, ea)) {
			e->ApplyDamage(railgun_.damage);
			SpawnExplosion_(e->GetWorldPosition(), 16, 0.22f, 0.30f);
			AddSP_(kSPGainPerDamage_ * 2.0f);

			// 多段ヒットさせたくないなら：当たった瞬間に消す
			railgun_.active = false;
			break;
		}
	}
}

// charge01: 0..1
void GameScene::SpawnPlayerBulletScaled_(const Vector3& p, int facingSign, float charge01) {

	// ちょい気持ち良く：中盤から伸びる（好み）
	float t = std::clamp(charge01, 0.0f, 1.0f);
	float eased = t * t; // EaseInQuad（好きなら変えてOK）

	PlayerBullet b;
	b.pos = p;
	b.vel = {0.55f * (float)facingSign, 0.0f, 0.0f};

	// サイズ：通常0.22 → 最大0.55
	const float rMin = 0.22f;
	const float rMax = 0.55f;
	b.r = rMin + (rMax - rMin) * eased;

	// 威力：1 → 最大5（整数にしたいなら丸める）
	const float dmgMin = 1.0f;
	const float dmgMax = 5.0f;
	float dmgF = dmgMin + (dmgMax - dmgMin) * eased;
	b.damage = (int)std::round(dmgF); // 1..5

	// 寿命もちょい伸ばす（任意）
	b.life = 1.0f + 0.6f * eased;

	playerBullets_.push_back(b);
}

void GameScene::DrawBossHPUI_() {
	if (!bossSpawned_)
		return;
	if (!bossEnemy_ || bossEnemy_->IsDead())
		return;
	if (!bossHpBack_ || !bossHpFill_)
		return;

	// ★ここは Enemy のAPIに合わせて置換する
	// 例: int hp = bossEnemy_->GetHP();
	//     int maxHp = bossEnemy_->GetMaxHP();
	int hp = bossEnemy_->GetHP();
	int maxHp = bossEnemy_->GetMaxHP();

	float ratio = (maxHp > 0) ? (float)hp / (float)maxHp : 0.0f;
	ratio = std::clamp(ratio, 0.0f, 1.0f);

	// 右上固定：Initializeで置いた座標のまま「横幅だけ」変える
	bossHpBack_->Draw();

	bossHpFill_->SetSize({bossHpBarW_ * ratio, bossHpBarH_});
	bossHpFill_->Draw();
}
