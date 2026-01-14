#pragma once
#include "KamataEngine.h"
#include "Transform.h" 
#include "MapChipField.h"
#include "Enemy.h"  
#define NOMINMAX
#include <algorithm>
#include <vector>
#include <array>
#include <cmath>   // std::sin, std::cos, std::lerp


#undef min
#undef max

class MapChipField;
class Enemy;

/// <summary>
/// 自キャラ
/// </summary>
class Player {
public:
	// マップとの当たり判定情報
	struct CollisionMapInfo {
		bool isHitCeiling = false; // 天井衝突フラグ
		bool isHitGround = false;  // 着地フラグ
		bool isHitWall = false;    // 壁接触フラグ
		bool hitWallRight = false; // 右側の壁に当たった
		bool hitWallLeft = false;  // 左側の壁に当たった
		Vector3 move = {0.0f, 0.0f, 0.0f}; // 実際に移動できた量
	};

	enum Corner {
		kRightBottom, // 右下
		kLeftBottom,  // 左下
		kRightTop,    // 右上
		kLeftTop,     // 左上
		kNumCorner    // 要素数
	};

	enum class NormalShotType {
		None,
		Tap,    // 通常弾
		Charge, // チャージ弾
	};

	NormalShotType ConsumeNormalShotRequest() {
		NormalShotType t = normalShotReq_;
		normalShotReq_ = NormalShotType::None;
		return t;
	}

	int GetAmmo() const { return ammo_; }
	bool IsReloading() const { return reloadTimer_ > 0.0f; }
	float GetCharge01() const { return std::clamp(chargeTimer_ / kChargeSec_, 0.0f, 1.0f); }


	// デストラクタ
	~Player();

	/// <summary>
	/// 初期化
	/// </summary>
	/// <param name="model"></param>
	/// <param name="textureHandle"></param>
	void Initialize(KamataEngine::Model* model,KamataEngine::Camera* camera, const KamataEngine::Vector3& position);

	/// <summary>
	/// 更新
	/// </summary>
	void Update();

	/// <summary>
	/// 描画
	/// </summary>
	void Draw();

	// ワールドトランスフォームへの const 参照を返す
	const KamataEngine::WorldTransform& GetWorldTransform() const { return worldTransform_; }

	const KamataEngine::Vector3& GetVelocity() const { return velocity_; }

	// マップチップのセッター
	void SetMapChipField(MapChipField* mapChipField) { mapChipField_ = mapChipField; }

	void MoveInput();

	void CheckCollisionMap(CollisionMapInfo& info); // スライドの「マップ衝突判定」

	void CheckCollisionTop(CollisionMapInfo& info);
	void CheckCollisionBottom(CollisionMapInfo& info);
	void CheckCollisionRight(CollisionMapInfo& info);
	void CheckCollisionLeft(CollisionMapInfo& info);

	Vector3 CornerPosition(const Vector3& center, Corner corner);

	void ApplyCollisionResult(const CollisionMapInfo& info);

	void HandleCeilingCollision(const CollisionMapInfo& info);

	// 接地状態の切り替え処理
	void SwitchLandingState(const CollisionMapInfo& info);

	void HandleWallCollision(const CollisionMapInfo& info);

	Vector3 GetWorldPosition();

	AABB GetAABB(); // AABBを取得する関数

	void OnCollision(const Enemy* enemy);

	// デスフラグゲッター
	bool IsDead() const { return isDead_; }

	float EaseIn(float start, float end, float t);

	float EaseOut(float start, float end, float t);


	 int GetHP() const { return hp_; }

	 // 右向き:+1 / 左向き:-1 を返す
	 int GetFacingDir() const { return (lrDirection_ == LRDirection::kRight) ? +1 : -1; }


	 bool IsInvincible() const { return invTimer_ > 0.0f; }

	 void SyncTransformOnly();

	 // Player.h (public:)
	 void ApplyDamage(int dmg = 1, const KamataEngine::Vector3* fromWorldPos = nullptr);

bool ConsumeRailgunRequest() {
		 if (!IsOverdrive()) {
			 return false;
		 }

		 // オーバードライブ中は通常攻撃入力を超電磁砲に変換
		 if (normalShotReq_ != NormalShotType::None) {
			 normalShotReq_ = NormalShotType::None;

			 spGauge_ = std::max(0.0f, spGauge_ - kOverdriveDrainPerShot_);
			 if (spGauge_ <= 0.0f) {
				 powerState_ = PowerState::Normal;
			 }
			 return true;
		 }

		 return false;
	 }



	 int GetFacingSign() const { return (lrDirection_ == LRDirection::kRight) ? +1 : -1; }
	 bool IsOnWall() const { return onWall_; }

	 float GetSPGauge01() const { return spGauge_; }
	 bool IsOverdrive() const { return powerState_ == PowerState::RailgunOverdrive; }

	 void AddSP(float v) { spGauge_ = std::clamp(spGauge_ + v, 0.0f, 1.0f); }

	 // public
	 bool ConsumeLaserRequest();

	 // Player.h の public: に追加
	 struct NormalShotRequest {
		 bool fire = false;     // 発射する？
		 float charge01 = 0.0f; // 0..1（チャージ量）
	 };

	 // Player.h の public: に追加
	 NormalShotRequest ConsumeNormalShotRequestEx() {
		 NormalShotRequest r = normalShotReqEx_;
		 normalShotReqEx_ = {};
		 return r;
	 }


 private:
	// ワールド変換データ
	KamataEngine::WorldTransform worldTransform_;
	// モデル
	KamataEngine::Model* model_ = nullptr;
	// カメラ
	KamataEngine::Camera* camera_ = nullptr;
	KamataEngine::Vector3 velocity_ = {};

	// 向き（左右）
	enum class LRDirection {
		kRight,
		kLeft,
	};
	LRDirection lrDirection_ = LRDirection::kRight;

	float turnFirstRotationY_ = 0.0f;                // 旋回開始時の角度
	float turnTimer_ = 0.0f;                         // 旋回時間
	static inline const float kAcceleration = 0.08f; // 移動速度
	static inline const float kAttenuation = 0.3f;   // 減速率
	static inline const float kLimitRunSpeed = 0.1f; // 最大速度
	static inline const float kTimeRun = 0.1f;       // 旋回時間<秒>

	bool onGround_ = true;                                  // 地面にいるかどうか
	static inline const float kGravityAcceleration = 0.02f; // 重力加速度
	static inline const float kLimitFallSpeed = 0.3f;       // 最大落下速度
	static inline const float kJumpAcceleration = 0.4f;     // ジャンプ速度
	static inline const float kAttenuationLanding = 0.5f;   // 着地時の速度減衰率

	static inline const float kAttenuationWall = 0.3f; // 例（減衰30%）

	// マップチップのポインタ
	MapChipField* mapChipField_ = nullptr;

	// キャラクターの当たり判定サイズ
	static inline const float kWidth = 0.99f;
	static inline const float kHeight = 0.99f;

	// デスフラグ
	bool isDead_ = false;

	// QoL: ジャンプ改善
	float coyoteTimer_ = 0.0f;                         // 地面を離れてからの猶予
	float jumpBuffer_ = 0.0f;                          // 先行入力
	static inline const float kCoyoteTime = 0.10f;     // 秒
	static inline const float kJumpBufferTime = 0.10f; // 秒


	   // --- 被弾まわり ---
	int hp_ = 3;
	float invTimer_ = 0.0f;                   // 無敵残り秒
	static constexpr float kIFrameSec = 1.0f; // 無敵時間
	static constexpr float kKnockX = 0.22f;   // ノックバックX
	static constexpr float kKnockY = 0.35f;   // ノックバックY

	void TakeHit_(const KamataEngine::Vector3& fromPos);

	// --- ジャンプ系 ---
	int jumpCount_ = 0;
	static constexpr int kMaxJump_ = 2;

	static inline const float kAirAcceleration = 0.006f; // 地上より弱く
	static inline const float kAirControlRate = 0.98f;   // 空中減衰は弱め


	// --- 壁 ---
	bool onWallL_ = false;
	bool onWallR_ = false;
	bool onWall_ = false;
	static constexpr float kWallSlideSpeed_ = -0.08f; // 落下速度を制限（好み）
	static constexpr float kWallJumpX_ = 0.22f;
	static constexpr float kWallJumpY_ = 0.42f;
	static constexpr float kWallStickTime_ = 0.12f; // 壁に触れた直後の猶予
	float wallStickTimer_ = 0.0f;

	// --- ダッシュ ---
	bool isDashing_ = false;
	float dashTimer_ = 0.0f;
	float dashCool_ = 0.0f;
	static constexpr float kDashSec_ = 0.16f;
	static constexpr float kDashCoolSec_ = 2.00f;
	float dashStartX_ = 0.0f;                     // ★追加：開始X
	static constexpr float kDashDistance_ = 6.0f; // ★追加：移動距離（ワールド単位で調整）
	static constexpr float kDashSpeed_ = 0.28f;

	// --- 攻撃入力通知（GameSceneへ）---
	float shootCool_ = 0.0f;
	static constexpr float kShootCoolSec_ = 0.12f;


	// --- SPゲージ / 超電磁砲モード ---
	enum class PowerState {
		Normal,
		RailgunOverdrive,
	};
	PowerState powerState_ = PowerState::Normal;

	float spGauge_ = 0.0f; // 0.0f ～ 1.0f
	static constexpr float kSPMax_ = 1.0f;

	// 溜まり方（調整用）
	static constexpr float kSPGainPerHit_ = 0.08f;   // 雑魚に1発当てたら+0.08 みたいな
	static constexpr float kSPGainBossRate_ = 0.35f; // ボスは吸収量を減らす

	// 減り方（調整用）
	static constexpr float kOverdriveDrainPerSec_ = 0.35f;  // 1秒で0.35減る
	static constexpr float kOverdriveDrainPerShot_ = 0.06f; // 発射ごとに減る（好み）

	// --- 通常攻撃：弾数 / リロード / チャージ ---
	int ammo_ = 12;
	static constexpr int kAmmoMax_ = 12;

	float reloadTimer_ = 0.0f;
	static constexpr float kReloadSec_ = 1.0f;      // リロード時間（好みで）
	static constexpr float kReloadCoolLock_ = 0.0f; // 追加で硬直入れたいなら

	bool isCharging_ = false;
	float chargeTimer_ = 0.0f;
	static constexpr float kChargeSec_ = 0.6f;     // フルチャージまで
	static constexpr float kMinChargeSec_ = 0.15f; // これ未満は通常弾扱い

	NormalShotType normalShotReq_ = NormalShotType::None;

	// --- レーザー攻撃（弾数/リロード/チャージ無関係）---
	float laserCool_ = 0.0f;
	static constexpr float kLaserCoolSec_ = 0.35f;

	bool wantLaser_ = false;

	// --- 攻撃入力用 ---
	bool wasChargeButtonDown_ = false;

	// Player.h の private: に追加
	NormalShotRequest normalShotReqEx_{};


};