#include "Player.h"
#include <assert.h>
#include <numbers>
#include <cmath>
#include <algorithm>


using namespace KamataEngine;

// === 1) Initialize ===
void Player::Initialize(KamataEngine::Model* model, KamataEngine::Camera* camera, const KamataEngine::Vector3& position) {
	assert(model);
	assert(camera);

	model_ = model;
	camera_ = camera;

	worldTransform_.Initialize();
	worldTransform_.translation_ = position;
	worldTransform_.rotation_.y = std::numbers::pi_v<float> / 2.0f; // 右向き


}

// === 2) Update（通常処理を集約） ===
void Player::Update() {

	// 入力・移動
	MoveInput();

	// マップ衝突＆反映
	CollisionMapInfo info;
	info.move = velocity_;
	CheckCollisionMap(info);
	HandleCeilingCollision(info);
	HandleWallCollision(info);
	ApplyCollisionResult(info);
	SwitchLandingState(info);

	const float dt = 1.0f / 60.0f;

	// ゲージMAXでオーバードライブ突入
	if (powerState_ == PowerState::Normal) {
		if (spGauge_ >= 1.0f) {
			powerState_ = PowerState::RailgunOverdrive;
		}
	} else {
		// オーバードライブ中は減る
		spGauge_ -= kOverdriveDrainPerSec_ * dt;
		if (spGauge_ <= 0.0f) {
			spGauge_ = 0.0f;
			powerState_ = PowerState::Normal;
		}
	}


	// 旋回見た目
	if (turnTimer_ > 0.0f) {
		turnTimer_ -= 1.0f / 60.0f;
		float dstTable[] = {std::numbers::pi_v<float> / 2.0f, std::numbers::pi_v<float> * 3.0f / 2.0f};
		float dst = dstTable[static_cast<uint32_t>(lrDirection_)];
		float t = 1.0f - (turnTimer_ / kTimeRun);
		worldTransform_.rotation_.y = std::lerp(turnFirstRotationY_, dst, t);
	} else {
		float dstTable[] = {std::numbers::pi_v<float> / 2.0f, std::numbers::pi_v<float> * 3.0f / 2.0f};
		worldTransform_.rotation_.y = dstTable[static_cast<uint32_t>(lrDirection_)];
	}

	// 行列更新（攻撃用WTは無し）
	UpdateWorldTransform(worldTransform_);

	invTimer_ = std::max(0.0f, invTimer_ - (1.0f / 60.0f));
	wallStickTimer_ = std::max(0.0f, wallStickTimer_ - (1.0f / 60.0f));
	shootCool_ = std::max(0.0f, shootCool_ - (1.0f / 60.0f));
	dashTimer_ = std::max(0.0f, dashTimer_ - (1.0f / 60.0f));
	dashCool_ = std::max(0.0f, dashCool_ - (1.0f / 60.0f));
	laserCool_ = std::max(0.0f, laserCool_ - (1.0f / 60.0f));


	// Update() の最後の方（クール減算の後でOK）
	if (isDashing_) {
		if (dashTimer_ <= 0.0f) {
			isDashing_ = false;
			velocity_.x = 0.0f; // ★止める（好みで残してもOK）
		}
	}
}

void Player::Draw() {
	SyncTransformOnly(); // ← これを先頭に入れて確実に同期
	if (invTimer_ > 0.0f) {
		int blink = static_cast<int>(invTimer_ * 20.0f) & 1;
		if (blink == 0)
			return;
	}
	model_->Draw(worldTransform_, *camera_);
}
 

void Player::MoveInput() {
	const float dt = 1.0f / 60.0f;
	auto* in = Input::GetInstance();

	    // ★攻撃中ロック：一切操作不可
	if (attackLock_) {
		return;
	}


	// =========================
	// 入力バッファ更新
	// =========================
	bool jumpTrig = in->TriggerKey(DIK_UP) || in->TriggerKey(DIK_SPACE) || in->TriggerKey(DIK_Z);

	if (jumpTrig) {
		jumpBuffer_ = kJumpBufferTime;
	} else {
		jumpBuffer_ = std::max(0.0f, jumpBuffer_ - dt);
	}

	// コヨーテタイム
	if (onGround_) {
		coyoteTimer_ = kCoyoteTime;
	} else {
		coyoteTimer_ = std::max(0.0f, coyoteTimer_ - dt);
	}


	// ★ダッシュ中は操作を一切受け付けない
	if (isDashing_) {
		return;
	}

	// ★ダッシュ開始（クール中は不可）
	if (dashCool_ <= 0.0f && in->TriggerKey(DIK_LSHIFT)) {
		isDashing_ = true;
		dashTimer_ = kDashSec_;
		dashCool_ = kDashCoolSec_;

		float dir = (float)GetFacingSign();
		velocity_.x = dir * kDashSpeed_;
		velocity_.y = 0.0f; // 必要なら空中だけ0にする等も可

		return; // ★開始したフレームも他入力無視
	}


	// =========================
	// 壁ジャンプ（最優先）
	// =========================
	if (!onGround_ && onWall_ && wallStickTimer_ > 0.0f && jumpBuffer_ > 0.0f) {
		float dir = onWallR_ ? -1.0f : +1.0f;

		velocity_.x = dir * kWallJumpX_;
		velocity_.y = kWallJumpY_;

		jumpBuffer_ = 0.0f;
		onGround_ = false;
		jumpCount_ = 1; // 2段目は残す
		wallStickTimer_ = 0.0f;

		return; // ★ 壁ジャンプしたら他の入力は無視
	}

	// =========================
	// 通常ジャンプ / 二段ジャンプ
	// =========================
	if ((onGround_ || coyoteTimer_ > 0.0f) && jumpBuffer_ > 0.0f) {
		velocity_.y = kJumpAcceleration;
		onGround_ = false;
		coyoteTimer_ = 0.0f;
		jumpBuffer_ = 0.0f;
		jumpCount_ = 1;
	} else if (!onGround_ && jumpBuffer_ > 0.0f && jumpCount_ < kMaxJump_) {
		velocity_.y = kJumpAcceleration * 0.95f; // 2段目少し弱め
		jumpBuffer_ = 0.0f;
		jumpCount_++;
	}



	// =========================
	// 横移動
	// =========================
	if (onGround_) {
		if (in->PushKey(DIK_D) || in->PushKey(DIK_A)) {
			Vector3 acc{};

			if (in->PushKey(DIK_D)) {
				if (velocity_.x < 0.0f) {
					velocity_.x *= (1.0f - kAttenuation);
				}
				acc.x += kAcceleration;

				if (lrDirection_ != LRDirection::kRight) {
					lrDirection_ = LRDirection::kRight;
					turnFirstRotationY_ = worldTransform_.rotation_.y;
					turnTimer_ = kTimeRun;
				}
			} else if (in->PushKey(DIK_A)) {
				if (velocity_.x > 0.0f) {
					velocity_.x *= (1.0f - kAttenuation);
				}
				acc.x -= kAcceleration;

				if (lrDirection_ != LRDirection::kLeft) {
					lrDirection_ = LRDirection::kLeft;
					turnFirstRotationY_ = worldTransform_.rotation_.y;
					turnTimer_ = kTimeRun;
				}
			}

			velocity_ += acc;
			velocity_.x = std::clamp(velocity_.x, -kLimitRunSpeed, kLimitRunSpeed);
		} else {
			velocity_.x *= (1.0f - kAttenuation);
		}
	}
else {
	// =========================
	// 空中移動（横操作あり）
	// =========================
	if (in->PushKey(DIK_D)) {
		velocity_.x += kAirAcceleration;
		velocity_.x = std::min(velocity_.x, kLimitRunSpeed);
		lrDirection_ = LRDirection::kRight;
	} else if (in->PushKey(DIK_A)) {
		velocity_.x -= kAirAcceleration;
		velocity_.x = std::max(velocity_.x, -kLimitRunSpeed);
		lrDirection_ = LRDirection::kLeft;
	} else {
		// 空中では減衰を弱める
		velocity_.x *= kAirControlRate;
	}

	// 重力
	velocity_.y -= kGravityAcceleration;
	velocity_.y = std::max(velocity_.y, -kLimitFallSpeed);
}


	// =========================
	// 可変ジャンプ（キー離し）
	// =========================
	bool jumpHeld = in->PushKey(DIK_W) || in->PushKey(DIK_SPACE) || in->PushKey(DIK_UP);

	if (!jumpHeld && !onGround_ && velocity_.y > 0.0f) {
		velocity_.y *= 0.55f;
	}

	// =========================
	// 攻撃入力（チャージ量でサイズ/威力を変える）
	// =========================
	if (shootCool_ <= 0.0f) {

		bool down = in->PushKey(DIK_J);
		bool start = in->TriggerKey(DIK_J);

		// 押し始め
		if (start) {
			isCharging_ = true;
			chargeTimer_ = 0.0f;
		}

		// 押してる間
		if (isCharging_ && down) {
			chargeTimer_ += dt;
			chargeTimer_ = std::min(chargeTimer_, kChargeSec_); // 上限
		}

		// 離した瞬間
		if (isCharging_ && wasChargeButtonDown_ && !down) {

			// 0..1（ただし最小チャージ未満は 0 扱い）
			float c = 0.0f;
			if (chargeTimer_ >= kMinChargeSec_) {
				c = std::clamp(chargeTimer_ / kChargeSec_, 0.0f, 1.0f);
			}

			normalShotReqEx_.fire = true;
			normalShotReqEx_.charge01 = c;

			isCharging_ = false;
			chargeTimer_ = 0.0f;
			shootCool_ = kShootCoolSec_;
		}

		wasChargeButtonDown_ = down;
	}
}



void Player::CheckCollisionMap(CollisionMapInfo& info) {
	// 天井との衝突判定（上方向）
	CheckCollisionTop(info);

	// 地面との衝突判定（下方向）
	CheckCollisionBottom(info);

	// 壁との衝突判定（右方向）
	CheckCollisionRight(info);

	// 壁との衝突判定（左方向）
	CheckCollisionLeft(info);
}

Vector3 Player::CornerPosition(const Vector3& center, Corner corner) {
	Vector3 offsetTable[kNumCorner] = {
	    {+kWidth / 2.0f, -kHeight / 2.0f, 0}, // 右下
	    {-kWidth / 2.0f, -kHeight / 2.0f, 0}, // 左下
	    {+kWidth / 2.0f, +kHeight / 2.0f, 0}, // 右上
	    {-kWidth / 2.0f, +kHeight / 2.0f, 0}, // 左上
	};

	return center + offsetTable[static_cast<uint32_t>(corner)];
}

void Player::CheckCollisionTop(CollisionMapInfo& info) {
	if (info.move.y <= 0) {
		return;
	}

	std::array<Vector3, 4> positionsNew;
	for (uint32_t i = 0; i < positionsNew.size(); ++i) {
		positionsNew[i] = CornerPosition(worldTransform_.translation_ + info.move, static_cast<Corner>(i));
	}

	MapChipType mapChipType, mapChipTypeNext;
	bool hit = false;

	// 左上
	MapChipField::IndexSet indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kLeftTop]);
	mapChipType = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex);
	mapChipTypeNext = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex + 1); // ↓下
	if (mapChipType == MapChipType::kBlock && mapChipTypeNext != MapChipType::kBlock) {
		Vector3 prePos = worldTransform_.translation_;
		Vector3 preTop = CornerPosition(prePos, kLeftTop);
		MapChipField::IndexSet indexSetNow = mapChipField_->GetMapChipIndexSetByPosition(preTop);
		if (indexSetNow.yIndex != indexSet.yIndex) {
			hit = true;
		}
	}

	// 右上
	indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kRightTop]);
	mapChipType = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex);
	mapChipTypeNext = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex + 1); // ↓下
	if (mapChipType == MapChipType::kBlock && mapChipTypeNext != MapChipType::kBlock) {
		Vector3 prePos = worldTransform_.translation_;
		Vector3 preTop = CornerPosition(prePos, kRightTop);
		MapChipField::IndexSet indexSetNow = mapChipField_->GetMapChipIndexSetByPosition(preTop);
		if (indexSetNow.yIndex != indexSet.yIndex) {
			hit = true;
		}
	}

	if (hit) {
		indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kLeftTop]);
		MapChipField::Rect rect = mapChipField_->GetRectByIndex(indexSet.xIndex, indexSet.yIndex);
		info.move.y = std::max(0.0f, rect.bottom - (worldTransform_.translation_.y + kHeight / 2.0f));
		info.isHitCeiling = true;
	}
}


void Player::CheckCollisionBottom(CollisionMapInfo& info) {
	if (info.move.y >= 0) {
		return;
	}

	std::array<Vector3, 4> positionsNew;
	for (uint32_t i = 0; i < positionsNew.size(); ++i) {
		positionsNew[i] = CornerPosition(worldTransform_.translation_ + info.move, static_cast<Corner>(i));
	}

	MapChipType mapChipType, mapChipTypeNext;
	bool hit = false;

	// 左下
	MapChipField::IndexSet indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kLeftBottom]);
	mapChipType = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex);
	mapChipTypeNext = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex - 1); // 一つ上

	if (mapChipType == MapChipType::kBlock && mapChipTypeNext != MapChipType::kBlock) {
		// セル境界をまたいだかどうかチェック
		Vector3 prePos = worldTransform_.translation_;
		Vector3 preBottom = CornerPosition(prePos, kLeftBottom);
		MapChipField::IndexSet indexSetNow = mapChipField_->GetMapChipIndexSetByPosition(preBottom);

		if (indexSetNow.yIndex != indexSet.yIndex) {
			hit = true;
		}
	}

	// 右下も同様
	indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kRightBottom]);
	mapChipType = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex);
	mapChipTypeNext = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex - 1); // 一つ上

	if (mapChipType == MapChipType::kBlock && mapChipTypeNext != MapChipType::kBlock) {
		Vector3 prePos = worldTransform_.translation_;
		Vector3 preBottom = CornerPosition(prePos, kRightBottom);
		MapChipField::IndexSet indexSetNow = mapChipField_->GetMapChipIndexSetByPosition(preBottom);

		if (indexSetNow.yIndex != indexSet.yIndex) {
			hit = true;
		}
	}

	if (hit) {
		indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kLeftBottom]);
		MapChipField::Rect rect = mapChipField_->GetRectByIndex(indexSet.xIndex, indexSet.yIndex);

		info.move.y = std::min(0.0f, rect.top - (worldTransform_.translation_.y - kHeight / 2.0f));
		info.isHitGround = true;
	}
}

void Player::ApplyCollisionResult(const CollisionMapInfo& info) {
	// 判定によって変化した移動量分だけ、実装に座標に加算して移動させる
	worldTransform_.translation_ += info.move;
}

void Player::HandleCeilingCollision(const CollisionMapInfo& info) {
	// 天井に当たった？
	if (info.isHitCeiling) {
		DebugText::GetInstance()->ConsolePrintf("hit ceiling\n");

		// 上方向の速度を止める
		velocity_.y = 0;
	}
}

void Player::SwitchLandingState(const CollisionMapInfo& info) {
	if (onGround_) {
		// Y速度が上向き → ジャンプ開始
		if (velocity_.y > 0.0f) {
			onGround_ = false;
		} else {
			// 落下判定（床がなくなったら）
			bool hit = false;

			// 左右下端のマップチップを確認
			Vector3 leftBottom = CornerPosition(worldTransform_.translation_, kLeftBottom);
			Vector3 rightBottom = CornerPosition(worldTransform_.translation_, kRightBottom);

			MapChipField::IndexSet indexSet;
			MapChipType type;

			// 左下
			indexSet = mapChipField_->GetMapChipIndexSetByPosition(leftBottom);
			type = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex);
			if (type == MapChipType::kBlock) {
				hit = true;
			}

			// 右下
			indexSet = mapChipField_->GetMapChipIndexSetByPosition(rightBottom);
			type = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex);
			if (type == MapChipType::kBlock) {
				hit = true;
			}

			if (!hit) {
				onGround_ = false; // 落下開始
			}
		}
	} else {
		// 空中 → 接地処理
		if (info.isHitGround) {
			onGround_ = true;
			velocity_.y = 0.0f;
			jumpCount_ = 0; // ★追加
		}

	}
}

void Player::CheckCollisionRight(CollisionMapInfo& info) {
	if (info.move.x <= 0) {
		return;
	}

	std::array<Vector3, 4> positionsNew;
	for (uint32_t i = 0; i < positionsNew.size(); ++i) {
		positionsNew[i] = CornerPosition(worldTransform_.translation_ + info.move, static_cast<Corner>(i));
	}

	MapChipType mapChipType, mapChipTypeNext;
	bool hit = false;

	// 右上
	MapChipField::IndexSet indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kRightTop]);
	mapChipType = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex);
	{
		const uint32_t leftX = (indexSet.xIndex == 0) ? 0u : (indexSet.xIndex - 1);
		mapChipTypeNext = mapChipField_->GetMapChipTypeByIndex(leftX, indexSet.yIndex); // ← 左隣を安全に参照
	}
	if (mapChipType == MapChipType::kBlock && mapChipTypeNext != MapChipType::kBlock) {
		Vector3 prePos = worldTransform_.translation_;
		Vector3 preRight = CornerPosition(prePos, kRightTop);
		MapChipField::IndexSet indexSetNow = mapChipField_->GetMapChipIndexSetByPosition(preRight);
		if (indexSetNow.xIndex != indexSet.xIndex) {
			hit = true;
		}
	}

	// 右下
	indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kRightBottom]);
	mapChipType = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex);
	{
		const uint32_t leftX = (indexSet.xIndex == 0) ? 0u : (indexSet.xIndex - 1);
		mapChipTypeNext = mapChipField_->GetMapChipTypeByIndex(leftX, indexSet.yIndex);
	}
	if (mapChipType == MapChipType::kBlock && mapChipTypeNext != MapChipType::kBlock) {
		Vector3 prePos = worldTransform_.translation_;
		Vector3 preRight = CornerPosition(prePos, kRightBottom);
		MapChipField::IndexSet indexSetNow = mapChipField_->GetMapChipIndexSetByPosition(preRight);
		if (indexSetNow.xIndex != indexSet.xIndex) {
			hit = true;
		}
	}

	if (hit) {
		indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kRightBottom]);
		MapChipField::Rect rect = mapChipField_->GetRectByIndex(indexSet.xIndex, indexSet.yIndex);
		info.move.x = std::min(0.0f, rect.left - (worldTransform_.translation_.x + kWidth / 2.0f));
		info.isHitWall = true;
		info.hitWallRight = true; // ★追加
	}
}



void Player::CheckCollisionLeft(CollisionMapInfo& info) {
	if (info.move.x >= 0) {
		return;
	}

	std::array<Vector3, 4> positionsNew;
	for (uint32_t i = 0; i < positionsNew.size(); ++i) {
		positionsNew[i] = CornerPosition(worldTransform_.translation_ + info.move, static_cast<Corner>(i));
	}

	MapChipType mapChipType, mapChipTypeNext;
	bool hit = false;

	// 左上
	MapChipField::IndexSet indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kLeftTop]);
	mapChipType = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex);
	mapChipTypeNext = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex + 1, indexSet.yIndex); // →右
	if (mapChipType == MapChipType::kBlock && mapChipTypeNext != MapChipType::kBlock) {
		Vector3 prePos = worldTransform_.translation_;
		Vector3 preLeft = CornerPosition(prePos, kLeftTop);
		MapChipField::IndexSet indexSetNow = mapChipField_->GetMapChipIndexSetByPosition(preLeft);
		if (indexSetNow.xIndex != indexSet.xIndex) {
			hit = true;
		}
	}

	// 左下
	indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kLeftBottom]);
	mapChipType = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex, indexSet.yIndex);
	mapChipTypeNext = mapChipField_->GetMapChipTypeByIndex(indexSet.xIndex + 1, indexSet.yIndex); // →右
	if (mapChipType == MapChipType::kBlock && mapChipTypeNext != MapChipType::kBlock) {
		Vector3 prePos = worldTransform_.translation_;
		Vector3 preLeft = CornerPosition(prePos, kLeftBottom);
		MapChipField::IndexSet indexSetNow = mapChipField_->GetMapChipIndexSetByPosition(preLeft);
		if (indexSetNow.xIndex != indexSet.xIndex) {
			hit = true;
		}
	}

	if (hit) {
		indexSet = mapChipField_->GetMapChipIndexSetByPosition(positionsNew[kLeftBottom]);
		MapChipField::Rect rect = mapChipField_->GetRectByIndex(indexSet.xIndex, indexSet.yIndex);
		info.move.x = std::max(0.0f, rect.right - (worldTransform_.translation_.x - kWidth / 2.0f));
		info.isHitWall = true;
		info.hitWallLeft = true; // ★追加
	}
}


void Player::HandleWallCollision(const CollisionMapInfo& info) {
	// リセット
	onWallL_ = onWallR_ = onWall_ = false;

	if (!info.isHitWall)
		return;
	if (onGround_)
		return;

	// どっちの壁かを「衝突情報」で確定
	onWallR_ = info.hitWallRight;
	onWallL_ = info.hitWallLeft;
	onWall_ = onWallR_ || onWallL_;

	if (!onWall_)
		return;

	// 壁に触れたら猶予
	wallStickTimer_ = kWallStickTime_;

	// 壁スライド：落下速度を制限
	if (velocity_.y < kWallSlideSpeed_) {
		velocity_.y = kWallSlideSpeed_;
	}

	// 壁に吸い付く（横は止める）
	velocity_.x = 0.0f;
}



Vector3 Player::GetWorldPosition() { return worldTransform_.translation_; }

AABB Player::GetAABB() {
	Vector3 worldPos = GetWorldPosition();

	AABB aabb;
	aabb.min = {worldPos.x - kWidth / 2.0f, worldPos.y - kHeight / 2.0f, worldPos.z - kWidth / 2.0f};

	aabb.max = {worldPos.x + kWidth / 2.0f, worldPos.y + kHeight / 2.0f, worldPos.z + kWidth / 2.0f};

	return aabb;
}

void Player::OnCollision(const Enemy* enemy) {
	if (!enemy)
		return;
	AABB ea = enemy->GetAABB();
	Vector3 ep{(ea.min.x + ea.max.x) * 0.5f, (ea.min.y + ea.max.y) * 0.5f, (ea.min.z + ea.max.z) * 0.5f};
	ApplyDamage(1, &ep); // ← こちらに統一
}



float Player::EaseIn(float start, float end, float t) {
	// 指数イージング（InQuad: 最初ゆっくり）
	t = t * t;
	return start + (end - start) * t;
}


float Player::EaseOut(float start, float end, float t) {
	// 指数イージング（OutQuad: 加速して減速する）
	t = 1.0f - (1.0f - t) * (1.0f - t); // t を EaseOut に変換
	return start + (end - start) * t;
}


void Player::TakeHit_(const KamataEngine::Vector3& fromPos) {
	if (invTimer_ > 0.0f || isDead_)
		return;

	// HPを減らす
	if (--hp_ <= 0) {
		isDead_ = true;
		return;
	}

	// 方向判定（相手の位置→自分の位置の向きにノックバック）
	float dir = (worldTransform_.translation_.x >= fromPos.x) ? +1.0f : -1.0f;
	velocity_.x = kKnockX * dir;
	velocity_.y = kKnockY;
	onGround_ = false;

	// 無敵時間
	invTimer_ = kIFrameSec;
}

void Player::SyncTransformOnly() { UpdateWorldTransform(worldTransform_); }

void Player::ApplyDamage(int dmg, const KamataEngine::Vector3* fromWorldPos) {
	if (isDead_ || invTimer_ > 0.0f)
		return; // 無敵中/死亡中は無効

	hp_ -= std::max(1, dmg);
	invTimer_ = kIFrameSec; // 無敵付与

	// ノックバック（被弾元の方向へ押し返す）
	if (fromWorldPos) {
		KamataEngine::Vector3 me = GetWorldPosition();
		float dx = me.x - fromWorldPos->x;
		float dir = (dx >= 0.0f) ? +1.0f : -1.0f; // 右向き=+1, 左向き=-1（押し返す）
		velocity_.x += dir * kKnockX;
		velocity_.y = std::max(velocity_.y, kKnockY);
	} else {
		// 方向情報がないときの最小ノックバック
		velocity_.y = std::max(velocity_.y, kKnockY * 0.7f);
	}

	if (hp_ <= 0) {
		isDead_ = true;
		// 必要ならここで死亡演出トリガなど
	}
}

bool Player::ConsumeLaserRequest() {
	bool r = wantLaser_;
	wantLaser_ = false;
	return r;
}

bool Player::ConsumeRailgunRequest() {
	if (!IsOverdrive()) {
		return false;
	}

	// Ex方式の通常ショット要求をレールガンに変換
	if (normalShotReqEx_.fire) {
		normalShotReqEx_ = {}; // 消費

		spGauge_ = std::max(0.0f, spGauge_ - kOverdriveDrainPerShot_);
		if (spGauge_ <= 0.0f) {
			powerState_ = PowerState::Normal;
		}
		return true;
	}
	return false;
}

void Player::SetAttackLock(bool lock) {
	attackLock_ = lock;

	if (attackLock_) {
		// ★撃ってる間は慣性も止める（重み出る）
		velocity_.x = 0.0f;
		// 空中で撃てるなら、yは止めない方が自然（落下は継続）
		// velocity_.y = 0.0f; // 空中停止したいならON
	}
}


// デストラクタ
Player::~Player() {}