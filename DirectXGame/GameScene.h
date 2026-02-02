#pragma once
#include "CameraController.h"
#include "DeathParticles.h"
#include "Enemy.h"
#include "KamataEngine.h"
#include "MapChipField.h"
#include "Player.h"
#include "ResultScene.h"
#include "Skydome.h"
#include <algorithm>
#include <cmath>
#include <list>
#include <vector>
#include <functional>
#include <random>


class GameScene {
public:
	enum class Phase { kFadeIn, kPlay, kDeath, kFadeOut };

	~GameScene();

	void Initialize();
	void Update();
	void Draw();

	void GenerateBlocks();
	void CheckAllCollision();
	inline bool IsCollisionAABB(const AABB& a, const AABB& b);
	void UpdatePlayPhase(float dt, float dtFx);
	void UpdateDeathPhase();
	void ChangePhase();

	bool IsFinished() const { return finished_; }

	ResultScene::Kind GetResultKind() const { return resultKind_; }

	// ★ ここを public に
	enum class ExitTo { None, RetryGame, Title, Result };
	ExitTo GetExitTo() const { return exitTo_; }


	using ExitHook = std::function<void(ExitTo)>;
	void SetOnExitBegin(ExitHook cb) { onExitBegin_ = std::move(cb); }
	void SetOnExitComplete(ExitHook cb) { onExitComplete_ = std::move(cb); }
	void RequestExit(ExitTo to); // フェード開始

private:
	struct Pickup {
		Vector3 pos;
		float r = 0.4f; // 触れ判定半径
		bool taken = false;
	};
	std::vector<Pickup> pickups_;

	uint32_t textureHandle_ = 0;

	std::vector<std::vector<KamataEngine::WorldTransform*>> worldTransformBlocks_;
	KamataEngine::Model* playerModel_ = nullptr;
	KamataEngine::Model* enemyModel_ = nullptr;
	KamataEngine::Model* particleModel_ = nullptr;
	KamataEngine::Model* modelSkydome_ = nullptr;
	KamataEngine::Model* modelBlock_ = nullptr;


	KamataEngine::Camera camera_;
	KamataEngine::DebugCamera* debugCamera_ = nullptr;
	bool isDebugCameraActive = false;


	Player* player_ = nullptr;
	std::list<Enemy*> enemies_;
	DeathParticles* deathParticles_ = nullptr;
	Skydome skydome_;
	MapChipField* mapChipField_ = nullptr;
	CameraController* cameraController_ = nullptr;

	Sprite* fgOverlay_ = nullptr;

	KamataEngine::WorldTransform wtMid_;
	KamataEngine::Model* modelMid_ = nullptr;
	uint32_t texMid_ = 0;
	float midParallax_ = 0.6f; // カメラ追従の比率（0=背景寄り, 1=完全追従）
	float midMargin_ = 2.0f;   // 画面外余白

	Phase phase_ = Phase::kPlay;
	bool finished_ = false;

	ResultScene::Kind resultKind_ = ResultScene::Kind::GameOver;

	// ★ ポーズ
	bool paused_ = false;
	KamataEngine::Sprite* pauseOverlay_ = nullptr;
	int pauseSelected_ = 0; // 0:再開,1:リトライ,2:タイトル
	static constexpr int kPauseItems = 3;

	// ★ 終了リクエスト
	ExitTo exitTo_ = ExitTo::None;

	// GameScene.h の private に追加
	uint32_t bossGateX_ = UINT32_MAX; // 最初のG列
	bool bossSpawned_ = false;        // Bからボスを出したか
	uint32_t spawnLookAhead_ = 8;     // 先読みスポーン距離(列)

	// ユーティリティ
	void SpawnAheadEnemies_();
	void CheckBossGateAndSpawnBoss_();

	// ★ ここを private に
	void HandlePauseMenuInput();

	void DrawStockUI_();           // ストックUI描画

	KamataEngine::WorldTransform wtPickup_; 
	void CleanupDeadEnemies_();


	float superCD_ = 0.0f; // スーパーファイアワーク用の簡易CD

	Sprite* fade_ = nullptr;
	float fadeT_ = 1.0f; // 1=真っ黒, 0=透明
	int fadeDir_ = -1;   // -1:明るく(フェードイン), +1:暗く(フェードアウト), 0:停止
	ExitTo pendingExit_ = ExitTo::None;
	ExitHook onExitBegin_;
	ExitHook onExitComplete_;

	Enemy* bossEnemy_ = nullptr; // 生成したボスを保持
	void CullNonBossEnemies_();

	struct EnemyBullet {
		KamataEngine::Vector3 pos;
		KamataEngine::Vector3 vel;
		float r = 0.20f;   // 当たり半径（タイルが1.0なら 0.2 くらい）
		float life = 3.0f; // 最大寿命(秒) 画面外に出た時の保険
	};

	std::vector<EnemyBullet> enemyBullets_;

	// 弾のWT（再利用用）
	KamataEngine::WorldTransform wtEnemyBullet_;

	// 弾関連
	void SpawnEnemyBullet_(const KamataEngine::Vector3& p, const KamataEngine::Vector3& dir, float sp);
	void UpdateEnemyBullets_(float dt);
	void DrawEnemyBullets_();

	float introMarginTimer_ = 0.0f;

	struct DanmakuBullet {
		KamataEngine::Vector3 pos;
		KamataEngine::Vector3 vel; // フレームあたり
		float r;                   // 半径
		float life;                // 秒
		int bounces;               // 残りバウンド回数
	};

	std::vector<DanmakuBullet> danmakuBullets_;
	KamataEngine::WorldTransform wtDanmaku_; // 描画用

	// 画面端ワールドRect（カメラ位置・射影から復元）
	void GetCameraWorldRect_(float z, float& left, float& right, float& bottom, float& top);


	    // 必殺ゲージ（0.0〜1.0）
	float spGauge_ = 0.0f;

	// ヒット時のゲージ増加量（調整値）
	static constexpr float kSPGainPerDamage_ = 0.04f;  // 1/3にする
	static constexpr float kSPGainDanmakuHit_ = 0.01f; // こちらも弱め


	// UI（バー）
	KamataEngine::Sprite* spGaugeBack_ = nullptr;
	KamataEngine::Sprite* spGaugeFill_ = nullptr;

	// UIヘルパ
	void AddSP_(float v); // ゲージ加算（Clamp）

	// GameScene.h の private に追記
	// --- ライフUI ---
	uint32_t texHeartOn_ = 0;
	uint32_t texHeartOff_ = 0;

	// ハート表示設定
	int lifeIconSize_ = 28; // 1個のサイズ(px)
	int lifeIconGap_ = 6;   // 余白
	int lifeMarginL_ = 16;  // 左上マージンX
	int lifeMarginT_ = 14;  // 左上マージンY

	void DrawLifeUI_(); // 宣言

	Enemy* FindNearestEnemy_(const KamataEngine::Vector3& from, float radius);


	// GameScene.h
	std::vector<KamataEngine::Sprite*> lifeOn_;
	std::vector<KamataEngine::Sprite*> lifeOff_;

	// --- プレイヤー弾 ---
	struct PlayerBullet {
		KamataEngine::Vector3 pos;
		KamataEngine::Vector3 vel;
		float r = 0.18f;   // 当たり半径
		float life = 1.5f; // 寿命
		int damage = 1;

		float scale = 0.35f; // ★追加：描画スケール
	};


	std::vector<PlayerBullet> playerBullets_;
	KamataEngine::WorldTransform wtPlayerBullet_; // 描画用（使い回し）

	void SpawnPlayerBullet_(const KamataEngine::Vector3& p, int facingSign);
	void UpdatePlayerBullets_(float dt);
	void DrawPlayerBullets_();

	// --- 超電磁砲（レールガン） ---
	struct Railgun {
		bool active = false;
		float t = 0.0f;
		float duration = 0.18f;
		Vector3 origin{};
		int dir = +1;
		float length = 18.0f;
		float thickness = 0.20f;
		int damage = 3;
		bool didHit = false; // この発射でダメージを与えたか

		// ★追加：同一発射での多重抽選防止
		bool rolled = false;
	};

	Railgun railgun_;

	void ActivateRailgun_(const KamataEngine::Vector3& origin, int facingSign);
	void UpdateRailgun_(float dt);
	void DrawRailgun_();
	void CheckRailgunHit_(); // 敵に当てる

	void SpawnPlayerBulletScaled_(const Vector3& p, int facingSign, float charge01);

	void HandlePlayerAttackRequest_(float dt);

	// --- ボスHP UI ---
	KamataEngine::Sprite* bossHpBack_ = nullptr;
	KamataEngine::Sprite* bossHpFill_ = nullptr;

	float bossHpBarW_ = 320.0f;
	float bossHpBarH_ = 18.0f;
	float bossHpMarginR_ = 22.0f;
	float bossHpMarginT_ = 18.0f;

	void DrawBossHPUI_();

	// --- 超電磁砲RUSH ---
	bool rushActive_ = false;
	float rushTimer_ = 0.0f;
	static constexpr float kRushDuration_ = 10.0f;

	// 抽選演出（簡易フラッシュ）
	float rushFlash_ = 0.0f; // 0..1

	// RNG（継続抽選用）
	std::mt19937 rng_{std::random_device{}()};

	// RUSH操作
	void TryActivateRush_();
	void UpdateRush_(float dt);
	bool RollRushContinue_(Enemy* hitEnemy);
	void OnRushWinFX_();

	void UpdateCutin_(float dt);

	void StartHitstop_(float sec);

	void StartSlowmo_(float scale, float sec);

	// ===== Slow / Hitstop =====
	float timeScale_ = 1.0f; // 0.0〜1.0（演出用）
	float timeScaleTarget_ = 1.0f;
	float timeScaleTimer_ = 0.0f; // スローモ残り秒

	float hitstopTimer_ = 0.0f; // ヒットストップ残り秒（>0 の間は更新ほぼ止める）

	float dtFx_ = 1.0f;

	// ===== Cut-in =====
	Sprite* cutin_ = nullptr;
	float cutinTimer_ = 0.0f;
	float cutinDuration_ = 0.20f; // 0.2秒くらいが気持ちいい
	bool cutinActive_ = false;
	Vector2 cutinPos_{-1280.0f, 0.0f}; // 画面左外
	Vector2 cutinTarget_{0.0f, 0.0f};

	// ===== Cut-in kind =====
	enum class CutinKind {
		None,
		Load,   // 装填
		Reload, // 再装填
	};
	CutinKind cutinKind_ = CutinKind::None;


	uint32_t texCutinLoad_ = 0;   // 装填
	uint32_t texCutinReload_ = 0; // 再装填

	void StartCutin_(CutinKind kind, float duration);

	void RebuildCutinSprite_(uint32_t texHandle);

	// ===== RUSH枠（3D Plane）=====
	KamataEngine::Model* modelRushFrame_ = nullptr;
	uint32_t texRushFrame_ = 0;
	KamataEngine::WorldTransform wtRushFrame_;

	Vector2 cutinSize_{960.0f, 540.0f}; // 好みで調整
	Vector2 cutinTargetPos_{0.0f, 0.0f};


	float rushFrameAlpha_ = 0.0f;
	float rushFramePhase_ = 0.0f;

	// 設定（好みで調整）
	float rushFrameDist_ = 1.0f;  // カメラからどれだけ手前に出すか（ワールド単位）
	float rushFrameScale_ = 8.0f; // 画面を覆う大きさ（FOVやdistに合わせて調整）

	void UpdateRushFrame3D_(float dt);
	void DrawRushFrame3D_();
};