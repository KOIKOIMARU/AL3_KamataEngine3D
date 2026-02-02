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
	modelRailgun_ = Model::CreateFromOBJ("beam", true);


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

// ===== Cut-in textures =====
	texCutinLoad_ = TextureManager::Load("souten.png");      // 装填
	texCutinReload_ = TextureManager::Load("saisouten.png"); // 再装填

	// 最初は装填でSpriteを作っておく（α=0なので見えない）
	cutin_ = Sprite::Create(texCutinLoad_, {0, 0}, {1, 1, 1, 0});
	cutin_->SetSize({1280, 720});

	// ===== RUSH枠（3D）初期化 =====
	modelRushFrame_ = KamataEngine::Model::CreateFromOBJ("cube", true);
	// ↑ resources/frame/frame.obj を読む想定
	// 例：resources/frame/frame.obj ではなく frame_plane.obj にしたいならフォルダ名合わせて

	texRushFrame_ = TextureManager::Load("uvChecker.png");

	wtRushFrame_.Initialize();
	wtRushFrame_.scale_ = {rushFrameScale_, rushFrameScale_, 1.0f};

	rushFrameAlpha_ = 0.0f;
	rushFramePhase_ = 0.0f;

	// Xキー案内（薄い表示）
	texXHint_ = TextureManager::Load("xKey.png"); // ★用意してね（透過PNG推奨）
	xHint_ = Sprite::Create(texXHint_, {0, 0}, {1, 1, 1, 0});
	xHint_->SetSize({96, 96}); // 好み
}

void GameScene::Update() {

	#ifdef _DEBUG
	if (Input::GetInstance()->TriggerKey(DIK_C)) {
		// デバッグカメラの有効/無効を切り替える
		isDebugCameraActive = !isDebugCameraActive;
	}



	#endif 

	const float dt = 1.0f / 60.0f;
	dtFx_ = dt * timeScale_;

	UpdateSPFullUIFX_(dtFx_);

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

	// ★ Cut-in中はゲーム進行を止めて、表示だけ更新
	if (cutinActive_) {
		cutinTimer_ -= dt;
		if (cutinTimer_ <= 0.0f) {
			cutinActive_ = false;
			cutinTimer_ = 0.0f;
		}

		// ★ここ追加：演出だけ更新する
		UpdateCutin_(dt);

		// カメラだけ更新（見た目用）
		if (isDebugCameraActive) {
			debugCamera_->Update();
			camera_.matView = debugCamera_->GetViewMatrix();
			camera_.matProjection = debugCamera_->GetProjectionMatrix();
			camera_.TransferMatrix();
		} else {
			camera_.UpdateMatrix();
		}

		player_->SyncTransformOnly();
		for (auto* e : enemies_)
			if (e)
				e->SyncTransformOnly();

		return;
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

	// ===== Slow / Hitstop update =====
	if (hitstopTimer_ > 0.0f) {
		hitstopTimer_ = std::max(0.0f, hitstopTimer_ - dt);

		// 見た目だけ更新（カメラ行列転送）
		if (isDebugCameraActive) {
			debugCamera_->Update();
			camera_.matView = debugCamera_->GetViewMatrix();
			camera_.matProjection = debugCamera_->GetProjectionMatrix();
			camera_.TransferMatrix();
		} else {
			camera_.UpdateMatrix();
		}
		return; // ★ゲーム進行は止める
	}

	if (timeScaleTimer_ > 0.0f) {
		timeScaleTimer_ = std::max(0.0f, timeScaleTimer_ - dt);
		if (timeScaleTimer_ <= 0.0f) {
			timeScaleTarget_ = 1.0f;
		}
	}

	// ふわっと変化
	timeScale_ = std::lerp(timeScale_, timeScaleTarget_, 0.20f);

	// 演出用dt
	dtFx_ = dt * timeScale_; // ★メンバにしておく（float dtFx_ を GameSceneに追加）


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
		UpdatePlayPhase(dt, dtFx_);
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

	// ①背景（天球）
	skydome_.Draw();

	// ②通常の3D
	if (phase_ == Phase::kPlay || phase_ == Phase::kFadeIn) {
		player_->Draw();
	}

	DrawChargeVFX_();

	for (Enemy* enemy : enemies_) {
		if (enemy && !enemy->IsDead()) {
			enemy->Draw();
		}
	}

	if (phase_ == Phase::kDeath && deathParticles_) {
		deathParticles_->Draw();
	}

	for (auto& line : worldTransformBlocks_) {
		for (WorldTransform* wt : line) {
			if (!wt)
				continue;
			UpdateWorldTransform(*wt);
			modelBlock_->Draw(*wt, camera_);
		}
	}

	if (phase_ == Phase::kPlay) {
		DrawPlayerBullets_();
		DrawRailgun_();
		DrawEnemyBullets_();
	}

	// ③最後：RUSH枠（3D）
	DrawRushFrame3D_();

	Model::PostDraw(); // ← これ必須！

	// ===== 2Dパス（スプライト）============================================
	Sprite::PreDraw(dx->GetCommandList(), Sprite::BlendMode::kNormal);

	DrawLifeUI_();  // ★← これを追加（ライフ左上）
	DrawStockUI_(); // SPゲージ（左下）
	DrawBossHPUI_();

	if (cutin_ && cutinActive_) {
		cutin_->Draw();
	}


	if (rushFlash_ > 0.0f && fade_) {
		// fade_ を白フラッシュとして一瞬だけ使う（色だけ変える）
		fade_->SetColor({1, 1, 1, rushFlash_ * 0.65f});
		fade_->Draw();
		// その後、いつもの黒フェードを描くなら SetColor を戻す（下の既存処理が黒にするなら不要）
	}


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

	delete cutin_;
	cutin_ = nullptr;


	delete modelRushFrame_;
	modelRushFrame_ = nullptr;


	delete fgOverlay_;
	fgOverlay_ = nullptr;

	delete bossHpBack_;
	bossHpBack_ = nullptr;
	delete bossHpFill_;
	bossHpFill_ = nullptr;

	for (auto* s : lifeOn_)
		delete s;
	for (auto* s : lifeOff_)
		delete s;
	lifeOn_.clear();
	lifeOff_.clear();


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

				AddSP_(kSPGainPerDamage_); // あるなら。無いならこの行消す

				pb.life = -1.0f; // 弾を消す（貫通させたいなら消さない）
				break;           // 1発で1体だけ当てる
			}
		}
	}


	// ★レールガンの当たり（発射中だけ）
	CheckRailgunHit_();
}



void GameScene::UpdatePlayPhase(float dt, float dtFx) {
	 
	(void)dt; 

	// ★ クリア条件：敵が全滅したらクリア
	if (bossSpawned_ && enemies_.empty()) {
		if (fadeDir_ == 0) { // 多重起動ガード
			resultKind_ = ResultScene::Kind::Clear;
			RequestExit(ExitTo::Result); // ← これでフェードアウト開始
		}
		return;
	}


	KamataEngine::Vector3 p = player_->GetWorldPosition();

	// RUSH 発動判定（SP満タンなら押せる）
	TryActivateRush_();

	// RUSH タイマー減少など更新
	UpdateRush_(dtFx);   

	UpdateRushFrame3D_(dtFx);


	// 天球の更新
	skydome_.Update();

	bool railLock = railgun_.active; // レールガン中はロック
	player_->SetAttackLock(railLock);
	// プレイヤーの更新
	player_->Update();

	UpdateChargeVFX_(dtFx);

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
		// float before = wt.translation_.x;
		wt.translation_.x = std::clamp(wt.translation_.x, minX, maxX);
		player_->SyncTransformOnly(); // ★必須

		// 押し戻した時に横速度を消したい場合（APIがあれば）
		// if (before != wt.translation_.x) { player_->ZeroXVelocity(); }
	}



	// ★押し戻し後の座標で撃つ
	HandlePlayerAttackRequest_(dtFx);

	UpdatePlayerBullets_(dtFx);
	UpdateRailgun_(dtFx);

	superCD_ = std::max(0.0f, superCD_ - dtFx);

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

	UpdateEnemyBullets_(dtFx);    

	// 全ての当たり判定の更新
	CheckAllCollision();

	
	    // ★ 追加：ゲート到達でボス導入
	CheckBossGateAndSpawnBoss_();

	
	// UpdatePlayPhase() の最後の方に
	introMarginTimer_ = std::max(0.0f, introMarginTimer_ - dtFx);
	if (introMarginTimer_ <= 0.0f) {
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

			enemies_.push_back(e);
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

void GameScene::AddSP_(float v) {
	if (rushActive_)
		return; // ★必殺技中は増やさない
	spGauge_ = std::clamp(spGauge_ + v, 0.0f, 1.0f);
}


void GameScene::DrawStockUI_() {
	if (!spGaugeBack_ || !spGaugeFill_)
		return;

	if (rushActive_) {
		spGaugeFill_->SetColor({0.4f, 0.9f, 1.0f, 0.95f}); // 例：青っぽく
	}


	const bool full = (spGauge_ >= 1.0f - 1e-3f);

	// 元の座標を保存（KamataEngineのSpriteがGetPosition無いなら、あなたが保持してる座標を使う）
	// ここでは固定で置いている前提で、毎回SetPositionで指定する方式にする
	const float gaugeW = 200.0f;
	const float gaugeH = 16.0f;
	const float margin = 18.0f;
	const float screenH = 720.0f;

	float baseX = margin;
	float baseY = screenH - margin - gaugeH;

	// ★満タン中のビリビリ（小さい揺れ）
	float shakeX = 0.0f, shakeY = 0.0f;
	float scaleY = 1.0f;

	if (full && !rushActive_) {
		float s = 0.8f + 1.8f * spFullPulse_; // 揺れ強さ
		shakeX = std::sin(spFullFxT_ * 60.0f) * 0.8f * s;
		shakeY = std::cos(spFullFxT_ * 47.0f) * 0.6f * s;
		scaleY = 1.0f + 0.08f * spFullPulse_; // 縦に脈動
	}

	// フラッシュ（満タン瞬間）
	float flashA = spFullFlash_ * 0.65f;

	// 位置反映
	spGaugeBack_->SetPosition({baseX + shakeX, baseY + shakeY});
	spGaugeFill_->SetPosition({baseX + shakeX, baseY + shakeY});

	// サイズ（ゲージ本体）
	float w = std::clamp(spGauge_, 0.0f, 1.0f) * gaugeW;
	spGaugeFill_->SetSize({w, gaugeH * scaleY});
	spGaugeBack_->SetSize({gaugeW, gaugeH * scaleY});

	// 色：満タン中はちょい明るく、フラッシュも足す
	if (full && !rushActive_) {
		spGaugeFill_->SetColor({1.0f, 0.92f, 0.25f, 0.95f});
	} else {
		spGaugeFill_->SetColor({1.0f, 0.85f, 0.2f, 0.95f});
	}

	spGaugeBack_->Draw();
	spGaugeFill_->Draw();

	// ★フラッシュの白重ね（白1x1を使って上に描く）
	if (flashA > 0.01f) {
		// 既に fade_ で白フラッシュやってるならそれを流用でもOK
		// ここでは spGaugeBack_ を使い回して色だけ変える案
		spGaugeBack_->SetColor({1, 1, 1, flashA});
		spGaugeBack_->Draw();
		spGaugeBack_->SetColor({0, 0, 0, 0.45f}); // 戻す
	}

	// ★X表示（ゲージの上に少し）
	if (xHint_ && xHintAlpha_ > 0.01f) {
		float hx = baseX + gaugeW + 18.0f + shakeX; // ゲージ右
		float hy = baseY - 26.0f + shakeY;          // 少し上
		xHint_->SetPosition({hx, hy});
		xHint_->Draw();
	}
}


void GameScene::CleanupDeadEnemies_() {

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


void GameScene::HandlePlayerAttackRequest_(float dt) {
	(void)dt;

	auto req = player_->ConsumeNormalShotRequestEx();
	bool wantShoot = req.fire || player_->ConsumeLaserRequest() || player_->ConsumeRailgunRequest();
	if (!wantShoot)
		return;

	int face = player_->GetFacingDir();
	Vector3 base = player_->GetWorldPosition();

	// ★調整値（ここだけ触ればOK）
	const float muzzleX = 0.45f; // 0.8 → 0.45
	const float muzzleY = 0.15f;
	const float muzzleZ = -0.05f; // -0.2 → -0.05（ほぼ面に近い）

	Vector3 railOrigin = base;
	railOrigin.y += muzzleY;
	railOrigin.z += muzzleZ;

	Vector3 shotOrigin = base;
	shotOrigin.x += muzzleX * (float)face;
	shotOrigin.y += muzzleY;
	shotOrigin.z += muzzleZ;

	if (rushActive_) {
		ActivateRailgun_(railOrigin, face);
		return;
	}

	if (req.fire) {
		// ★ここが溜め弾だけ離れる原因。まずは消すのが自然
		// shotOrigin.x += 0.7f * (float)face;

		shotOrigin.y += 0.2f;
		SpawnPlayerBulletScaled_(shotOrigin, face, req.charge01);
		return;
	}

	SpawnPlayerBullet_(shotOrigin, face);
}



//==============================
//  プレイヤー通常弾
//==============================
void GameScene::SpawnPlayerBullet_(const Vector3& p, int facingSign) {
	PlayerBullet b;
	b.pos = p;
	// b.pos.z += -0.2f;  // ★消す（ここでズラさない）

	b.vel = {0.55f * (float)facingSign, 0.0f, 0.0f};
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

// ★見た目倍率（好みで 2.0f～4.0f くらい）
		const float kVisualMul = 3.0f;

		float s = std::max(0.20f, b.r * 1.25f) * kVisualMul;
		wtPlayerBullet_.scale_ = {s, s, s};

		UpdateWorldTransform(wtPlayerBullet_);
		particleModel_->Draw(wtPlayerBullet_, camera_);
	}
}


//==============================
//  レールガン（簡易ビーム）
//==============================
void GameScene::ActivateRailgun_(const Vector3& origin, int facingSign) {
	railgun_.active = true;
	railgun_.t = 0.0f;
	railgun_.origin = origin;
	railgun_.dir = (facingSign >= 0) ? +1 : -1;

	railgun_.rolled = false;
	railgun_.didHit = false;

	if (rushActive_) {
		railgun_.duration = 0.50f;
		railgun_.growTime = 0.22f;  // ★伸び時間（好み）
		railgun_.maxLength = 22.0f; // ★最終長さ
		railgun_.thickness = 0.28f;
		railgun_.damage = 4;
	} else {
		railgun_.duration = 0.30f;
		railgun_.growTime = 0.16f;
		railgun_.maxLength = 18.0f;
		railgun_.thickness = 0.22f;
		railgun_.damage = 3;
	}
}


void GameScene::UpdateRailgun_(float dt) {
	if (!railgun_.active)
		return;

	int face = player_->GetFacingDir();
	Vector3 o = player_->GetWorldPosition();
	o.x += 0.8f * (float)face;
	o.y += 0.15f;
	o.z += -0.2f;

	railgun_.origin = o;
	railgun_.dir = (face >= 0) ? +1 : -1;

	railgun_.t += dt;
	if (railgun_.t >= railgun_.duration) {
		railgun_.active = false;
	}
}



void GameScene::DrawRailgun_() {
	if (!railgun_.active)
		return;

	float len = railgun_.GetCurrentLength(); // ★ここがポイント
	if (len <= 0.01f)
		return;

	const float visualThickness = railgun_.thickness * 2.2f;

	Vector3 start = railgun_.origin;
	Vector3 center = start;
	center.x += 0.5f * len * (float)railgun_.dir;

	wtDanmaku_.translation_ = center;
	wtDanmaku_.scale_ = {len, visualThickness, visualThickness};

UpdateWorldTransform(wtDanmaku_);
	if (modelRailgun_) {
		modelRailgun_->Draw(wtDanmaku_, camera_);
	}
}


void GameScene::CheckRailgunHit_() {
	if (!railgun_.active)
		return;
	if (railgun_.didHit)
		return;

	float len = railgun_.GetCurrentLength(); // ★伸び途中の長さ
	if (len <= 0.01f)
		return;

	float x0 = railgun_.origin.x;
	float x1 = railgun_.origin.x + len * (float)railgun_.dir;
	float left = std::min(x0, x1);
	float right = std::max(x0, x1);

	AABB beam;
	beam.min = {left, railgun_.origin.y - railgun_.thickness, -1.0f};
	beam.max = {right, railgun_.origin.y + railgun_.thickness, 1.0f};

	for (Enemy* e : enemies_) {
		if (!e || e->IsDead())
			continue;
		if (!IsCollisionAABB(beam, e->GetAABB()))
			continue;

		e->ApplyDamage(railgun_.damage);
		AddSP_(kSPGainPerDamage_ * 2.0f);

		if (rushActive_ && !railgun_.rolled) {
			railgun_.rolled = true;
			if (RollRushContinue_(e)) {
				rushTimer_ = kRushDuration_;
				OnRushWinFX_();
			}
		}

		railgun_.didHit = true;
		break;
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

void GameScene::TryActivateRush_() {
	if (rushActive_)
		return;
	if (spGauge_ < 1.0f)
		return;
	if (!Input::GetInstance()->TriggerKey(DIK_X))
		return;

	rushActive_ = true;
	rushTimer_ = kRushDuration_;

	// ★表示用：必殺技ゲージを満タンから減らす
	spGauge_ = 1.0f;

	cameraController_->AddHitstop(0.08f);
	cameraController_->AddShake(0.25f, 0.45f);
	rushFlash_ = 1.0f;

	StartCutin_(CutinKind::Load, 0.8f);
}

void GameScene::UpdateRush_(float dt) {
	if (!rushActive_)
		return;

	rushTimer_ -= dt;
	if (rushTimer_ <= 0.0f) {
		rushActive_ = false;
		rushTimer_ = 0.0f;
	}

	// ★必殺技中は残り時間に合わせてゲージを減らす
	if (rushActive_) {
		spGauge_ = std::clamp(rushTimer_ / kRushDuration_, 0.0f, 1.0f);
	} else {
		// 終了したら0に（好みで）
		spGauge_ = 0.0f;
	}

	// フラッシュ減衰
	rushFlash_ = std::max(0.0f, rushFlash_ - dt * 2.8f);
}

bool GameScene::RollRushContinue_(Enemy* hitEnemy) {
	float p = 0.35f;

	// ボスは上げすぎない（制御）だけ残すなら
	if (hitEnemy && hitEnemy->IsBoss()) {
		p = std::min(p, 0.40f);
	}

	p = std::clamp(p, 0.05f, 0.95f);

	std::uniform_real_distribution<float> dist(0.0f, 1.0f);
	return dist(rng_) < p;
}

void GameScene::OnRushWinFX_() {
	cameraController_->AddHitstop(0.10f);
	cameraController_->AddShake(0.45f, 0.80f);

	rushFlash_ = 1.0f;

	// ★ここを StartCutin_ に統一（再装填のカットイン）
	StartCutin_(CutinKind::Reload, 0.8f);
}

void GameScene::UpdateCutin_(float dt) {
	(void)dt;

	float elapsed = cutinDuration_ - cutinTimer_; // 0→duration

	// ★3段階（合計は duration に対する割合）
	float inT = cutinDuration_ * 0.20f;   // 20%
	float holdT = cutinDuration_ * 0.55f; // 55%
	float outT = cutinDuration_ * 0.25f;  // 25%

	float alpha = 0.0f;

	if (elapsed < inT) {
		float t = elapsed / inT; // 0..1
		alpha = t;               // 0→1
	} else if (elapsed < inT + holdT) {
		alpha = 1.0f; // 1 유지
	} else {
		float t = (elapsed - (inT + holdT)) / outT; // 0..1
		alpha = 1.0f - t;                           // 1→0
	}
	alpha = std::clamp(alpha, 0.0f, 1.0f);

	// ★スライド：左→中央（最初だけ強めに寄せる）
	float slideSpeed = 0.22f; // 0.18～0.28で好み
	cutinPos_.x = std::lerp(cutinPos_.x, cutinTargetPos_.x, slideSpeed);

	cutin_->SetPosition({cutinPos_.x, cutinPos_.y});
	cutin_->SetColor({1, 1, 1, alpha});
}



void GameScene::StartHitstop_(float sec) { hitstopTimer_ = std::max(hitstopTimer_, sec); }

void GameScene::StartSlowmo_(float scale, float sec) {
	timeScaleTarget_ = std::clamp(scale, 0.05f, 1.0f);
	timeScaleTimer_ = std::max(timeScaleTimer_, sec);
}

static KamataEngine::Vector3 GetCameraForwardFromView_(const KamataEngine::Matrix4x4& V) {
	// View行列の逆（=カメラWorld）を作れない場合の近似：
	// 多くの実装では view の 3列目（または3行目）が前方向に関係する。
	// まずは “よくある並び” を当てる。
	KamataEngine::Vector3 f = {-V.m[0][2], -V.m[1][2], -V.m[2][2]};
	float len = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
	if (len > 1e-6f) {
		f.x /= len;
		f.y /= len;
		f.z /= len;
	}
	return f;
}

void GameScene::UpdateRushFrame3D_(float dt) {
	if (!modelRushFrame_)
		return;

	float target = rushActive_ ? 1.0f : 0.0f;
	rushFrameAlpha_ = std::lerp(rushFrameAlpha_, target, rushActive_ ? 0.20f : 0.15f);
	rushFrameAlpha_ = std::clamp(rushFrameAlpha_, 0.0f, 1.0f);

	rushFramePhase_ += dt * 38.0f;
	float pulse = 1.0f + 0.01f * std::sin(rushFramePhase_ * 3.3f);

	// 前方向
	Vector3 forward = GetCameraForwardFromView_(camera_.matView);

	wtRushFrame_.translation_ = camera_.translation_ + forward * rushFrameDist_;

	// 回転は分からないので、板を常に「カメラの前」に置くだけでも見た目は出る
	// もし板が傾く/回るなら、OBJを "常に正面向き" にしたり、回転固定にする
	wtRushFrame_.rotation_ = {0, 0, 0};

	wtRushFrame_.scale_ = {rushFrameScale_ * pulse, rushFrameScale_ * pulse, 1.0f};
}

void GameScene::DrawRushFrame3D_() {
	if (!modelRushFrame_)
		return;
	if (rushFrameAlpha_ <= 0.01f)
		return;

	// ワールド行列更新
	UpdateWorldTransform(wtRushFrame_);

	// 描画
	modelRushFrame_->Draw(wtRushFrame_, camera_);
}

void GameScene::RebuildCutinSprite_(uint32_t texHandle) {
	if (cutin_) {
		delete cutin_;
		cutin_ = nullptr;
	}
	cutin_ = Sprite::Create(texHandle, {0, 0}, {1, 1, 1, 0});

	// ★フルスクリーン禁止：文字サイズにする
	cutin_->SetSize({cutinSize_.x, cutinSize_.y});
}

void GameScene::StartCutin_(CutinKind kind, float duration) {
	cutinKind_ = kind;

	cutinActive_ = true;
	cutinDuration_ = duration;
	cutinTimer_ = duration;

	// 種類で画像を切り替える
	uint32_t tex = (kind == CutinKind::Reload) ? texCutinReload_ : texCutinLoad_;
	RebuildCutinSprite_(tex);

	// ★中央に置きたい座標（画面サイズ固定ならこれでOK）
	const float screenW = 1280.0f;
	const float screenH = 720.0f;
	cutinTargetPos_.x = (screenW - cutinSize_.x) * 0.5f;
	cutinTargetPos_.y = (screenH - cutinSize_.y) * 0.45f; // “中央ちょい上” 好みで

	// ★左外から入れる（テクスチャ幅ぶん外）
	cutinPos_.x = -cutinSize_.x - 40.0f;
	cutinPos_.y = cutinTargetPos_.y;

	// 最初は透明
	cutin_->SetColor({1, 1, 1, 0});
	cutin_->SetPosition({cutinPos_.x, cutinPos_.y});
}

void GameScene::UpdateChargeVFX_(float dt) {
	if (!player_)
		return;

	// ★必殺技中はチャージVFXを完全に消す
	if (rushActive_ || railgun_.active) {
		chargeSparks_.clear();
		chargeSparkTimer_ = 0.0f;
		return;
	}

	float charge01 = player_->GetCharge01();
	bool charging = player_->IsChargingShot();

	if (!charging || charge01 <= 0.01f) {
		chargeSparkTimer_ = 0.0f; // ドバ出し防止
	} else {
		chargePhase_ += dt * (8.0f + 10.0f * charge01);

		float rate = 30.0f + 90.0f * charge01;
		chargeSparkTimer_ += dt * rate;

		Vector3 center = player_->GetWorldPosition();

		while (chargeSparkTimer_ >= 1.0f) {
			chargeSparkTimer_ -= 1.0f;

			float a = std::uniform_real_distribution<float>(0.0f, 6.28318f)(rng_);
			float r = 0.55f + 0.35f * std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_);
			float y = 0.10f + 0.45f * std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_);

			ChargeSpark s{};
			s.pos = center;
			s.pos.x += std::cos(a + chargePhase_) * r;
			s.pos.y += std::sin(a * 1.7f + chargePhase_ * 1.2f) * 0.15f + y;
			s.pos.z += -0.05f;
			s.life = 0.10f + 0.08f * std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_);
			s.size = 0.18f + 0.28f * charge01;

			chargeSparks_.push_back(s);
		}
	}

	for (auto& s : chargeSparks_) {
		s.life -= dt;
		s.pos.x += 0.02f * std::sin(chargePhase_ * 6.0f);
		s.pos.y += 0.02f * std::cos(chargePhase_ * 5.0f);
	}

	chargeSparks_.erase(std::remove_if(chargeSparks_.begin(), chargeSparks_.end(), [](const ChargeSpark& s) { return s.life <= 0.0f; }), chargeSparks_.end());
}



void GameScene::DrawChargeVFX_() {
	if (rushActive_ || railgun_.active)
		return;
	if (chargeSparks_.empty())
		return;

	for (const auto& s : chargeSparks_) {
		wtPlayerBullet_.translation_ = s.pos;
		wtPlayerBullet_.scale_ = {s.size, s.size, s.size};
		UpdateWorldTransform(wtPlayerBullet_);
		particleModel_->Draw(wtPlayerBullet_, camera_);
	}
}

void GameScene::UpdateSPFullUIFX_(float dt) {
	// 満タン判定
	const bool full = (spGauge_ >= 1.0f - 1e-3f);

	// 位相進行（揺れ用）
	spFullFxT_ += dt;

	// 満タン中は脈動、そうでなければ戻す
	if (full) {
		spFullPulse_ = 0.5f + 0.5f * std::sin(spFullFxT_ * 6.0f);
	} else {
		spFullPulse_ = std::lerp(spFullPulse_, 0.0f, 0.25f);
	}

	// 満タンになった瞬間のフラッシュ
	if (full && !spWasFull_) {
		spFullFlash_ = 1.0f;
		xHintAlpha_ = 0.85f;
	}
	spWasFull_ = full;

	// 減衰
	spFullFlash_ = std::max(0.0f, spFullFlash_ - dt * 3.0f);

	// Xヒントは満タン中うっすら維持、非満タンで消える
	float target = (full && !rushActive_) ? 0.45f : 0.0f;
	xHintAlpha_ = std::lerp(xHintAlpha_, target, (target > 0.0f) ? 0.08f : 0.20f);

	// Spriteにα反映（SetColorがある想定）
	if (xHint_) {
		xHint_->SetColor({1, 1, 1, xHintAlpha_});
	}
}
