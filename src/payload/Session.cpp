#include "payload/Session.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "core/Timer.h"

namespace {
    constexpr double   kPollMs               = 2.0;
    constexpr double   kIdlePollMs           = 50.0;
    constexpr uint64_t kResolveRetryMs       = 1000;
    constexpr jint     kMaxMissDelay         = 10;
    constexpr jint     kBlockHitOrdinal      = 1;
    constexpr jint     kHotbarSize           = 9;
    constexpr double   kTargetMemoryMs       = 3000.0;
    constexpr jint     kLocalFrameSize       = 64;
    constexpr uint64_t kPlayerInfoRetryMs    = 1000;
    constexpr jint     kMouseKeyOffset       = 100;
    constexpr double   kTapRangeBlocks       = 2.8;
    constexpr uint64_t kServerPollMs         = 1000;
    constexpr double   kMicrosecondsPerMs    = 1000.0;
    constexpr double   kJumpHoldMs           = 75.0;
    constexpr double   kJumpAimMemoryMs      = 1000.0;
    constexpr double   kJumpResetRangeBlocks = 4.5;
    constexpr double   kTapStartLimitMs      = 300.0;
    constexpr double   kLongestStopMs        = 150.0;
    constexpr int      kStoppedPolls         = 2;
    constexpr double   kHurtPauseMs          = 150.0;
    constexpr double   kSprintHoldMs         = 1000.0;
    constexpr double   kSprintReturnMs       = 100.0;
    constexpr double   kKnockbackWaitMs      = 200.0;
    constexpr double   kKnockbackMinMotionY  = 0.05;
    constexpr double   kStrikeBackMs         = 350.0;
    constexpr char     kGameThreadName[]     = "Client thread";
    constexpr char     kOlderMcpStackItem[]  = "theItem";

    struct GameNames {
        const char* minecraftClass;
        const char* containerScreenClass;
        const char* instance;
        const char* missDelay;
        const char* player;
        const char* screen;
        const char* mouseOver;
        const char* inventory;
        const char* currentItem;
        const char* mainInventory;
        const char* stackItem;
        const char* itemIdMethod;
        const char* hitType;
        const char* entityHit;
        const char* playerClass;
        const char* hurtTime;
        const char* entityId;
        const char* clientPlayerClass;
        const char* playerInfoClass;
        const char* playerInfo;
        const char* playerInfoGetter;
        const char* responseTime;
        const char* gameSettings;
        const char* forwardKey;
        const char* keyPressed;
        const char* keyCode;
        const char* entityClass;
        const char* posX;
        const char* posZ;
        const char* jumpKey;
        const char* onGround;
        const char* isSprinting;
        const char* motionY;
        const char* sprintKey;
        const char* attackKey;
        const char* keyPressTime;
        const char* serverClass;
        const char* serverGetter;
        const char* serverAddress;
    };

    constexpr GameNames kKnownNames[] = {
        {"net.minecraft.client.Minecraft",
         "net.minecraft.client.gui.inventory.GuiContainer",
         "field_71432_P",
         "field_71429_W",
         "field_71439_g",
         "field_71462_r",
         "field_71476_x",
         "field_71071_by",
         "field_70461_c",
         "field_70462_a",
         "field_151002_e",
         "func_150891_b",
         "field_72313_a",
         "field_72308_g",
         "net.minecraft.entity.player.EntityPlayer",
         "field_70737_aN",
         "field_145783_c",
         "net.minecraft.client.entity.AbstractClientPlayer",
         "net.minecraft.client.network.NetworkPlayerInfo",
         "field_175157_a",
         "func_175155_b",
         "field_78829_b",
         "field_71474_y",
         "field_74351_w",
         "field_74513_e",
         "field_74512_d",
         "net.minecraft.entity.Entity",
         "field_70165_t",
         "field_70161_v",
         "field_74314_A",
         "field_70122_E",
         "func_70051_ag",
         "field_70181_x",
         "field_151444_V",
         "field_74312_F",
         "field_151474_i",
         "net.minecraft.client.multiplayer.ServerData",
         "func_147104_D",
         "field_78845_b"},
        {"net.minecraft.client.Minecraft",
         "net.minecraft.client.gui.inventory.GuiContainer",
         "theMinecraft",
         "leftClickCounter",
         "thePlayer",
         "currentScreen",
         "objectMouseOver",
         "inventory",
         "currentItem",
         "mainInventory",
         "item",
         "getIdFromItem",
         "typeOfHit",
         "entityHit",
         "net.minecraft.entity.player.EntityPlayer",
         "hurtTime",
         "entityId",
         "net.minecraft.client.entity.AbstractClientPlayer",
         "net.minecraft.client.network.NetworkPlayerInfo",
         "playerInfo",
         "getPlayerInfo",
         "responseTime",
         "gameSettings",
         "keyBindForward",
         "pressed",
         "keyCode",
         "net.minecraft.entity.Entity",
         "posX",
         "posZ",
         "keyBindJump",
         "onGround",
         "isSprinting",
         "motionY",
         "keyBindSprint",
         "keyBindAttack",
         "pressTime",
         "net.minecraft.client.multiplayer.ServerData",
         "getCurrentServerData",
         "serverIP"},
        {"ave", "ayl", "S",  "ag", "h",   "m",   "s", "bi", "c",  "a", "d",   "b", "a",
         "d",   "wn",  "au", "c",  "bet", "bdc", "a", "b",  "c",  "t", "Y",   "h", "g",
         "pk",  "s",   "u",  "ac", "C",   "aw",  "w", "ae", "ai", "i", "bde", "D", "b"},
        {"bao", "bex", "M", "U", "h", "n", "t",  "bm", "c", "a", "e", "b",  "a", "g",  "yz", "ax", "c",   "blg", "", "",
         "",    "",    "u", "U", "h", "g", "sa", "s",  "u", "Y", "D", "ao", "w", "af", "ad", "i",  "bjn", "E",   "b"},
    };

    bool Failed(JNIEnv* env) {
        if (!env->ExceptionCheck()) return false;
        env->ExceptionClear();
        return true;
    }

    struct LazyField {
        jfieldID id      = nullptr;
        bool     missing = false;
    };

    struct Keys {
        jobject   forward      = nullptr;
        jobject   jump         = nullptr;
        jobject   sprint       = nullptr;
        jobject   attack       = nullptr;
        jclass    keyboard     = nullptr;
        jclass    mouse        = nullptr;
        jfieldID  pressed      = nullptr;
        jfieldID  code         = nullptr;
        jfieldID  pressTime    = nullptr;
        jmethodID isKeyDown    = nullptr;
        jmethodID isButtonDown = nullptr;
    };

    class Session {
    public:
        explicit Session(gamelink::Channel& channel) : channel_(channel) {}

        ~Session() {
            if (!env_) return;
            if (minecraft_) env_->DeleteGlobalRef(minecraft_);
            if (classClass_) env_->DeleteGlobalRef(classClass_);
            if (itemClass_) env_->DeleteGlobalRef(itemClass_);
            if (containerScreenClass_) env_->DeleteGlobalRef(containerScreenClass_);
            if (playerClass_) env_->DeleteGlobalRef(playerClass_);
            if (clientPlayerClass_) env_->DeleteGlobalRef(clientPlayerClass_);
            if (playerInfoClass_) env_->DeleteGlobalRef(playerInfoClass_);
            if (target_) env_->DeleteGlobalRef(target_);
            if (loader_) env_->DeleteGlobalRef(loader_);
            DeleteRefs(keys_);
            vm_->DetachCurrentThread();
        }

        Session(const Session&)            = delete;
        Session& operator=(const Session&) = delete;

        void Run() {
            const PreciseTimer timer;
            uint64_t           nextResolve = 0;
            SetStatus(gamelink::Status::Waiting);

            while (!ShouldUnload()) {
                if (!minecraft_) {
                    if (!unsupported_ && TickMs() >= nextResolve) {
                        TryResolve();
                        nextResolve = TickMs() + kResolveRetryMs;
                    }
                    timer.SleepMs(kIdlePollMs);
                    continue;
                }
                Poll();
                timer.SleepMs(kPollMs);
            }
            if (minecraft_ && env_->PushLocalFrame(kLocalFrameSize) == JNI_OK) {
                ReleaseKeys();
                env_->PopLocalFrame(nullptr);
            }
        }

    private:
        enum class Resolve { Found, Retry, Unsupported };
        enum class TapPhase { Idle, Waiting, Released };

        void SetStatus(gamelink::Status status) { channel_.status = static_cast<uint32_t>(status); }

        bool ShouldUnload() const {
            return channel_.unload || TickMs() > channel_.heartbeat + gamelink::kHeartbeatTimeoutMs;
        }

        void Poll() {
            if (env_->PushLocalFrame(kLocalFrameSize) != JNI_OK) {
                Failed(env_);
                return;
            }
            SetStatus(gamelink::Status::Active);
            if (channel_.noHitDelay) ClearMissDelay();
            const bool foreground = payload::OwnsForeground(channel_);
            if (!foreground) serverPublished_ = false;
            inGame_ = foreground && PublishGameState();
            if (!keys_.pressed && (channel_.tap != 0 || channel_.jumpReset != 0 || channel_.strikeBack != 0))
                ResolveKeys();
            if (keys_.pressed) {
                if (inGame_)
                    DriveKeys(NowMs());
                else
                    ReleaseKeys();
            }
            env_->PopLocalFrame(nullptr);
        }

        void ClearMissDelay() {
            const jint delay = env_->GetIntField(minecraft_, missDelay_);
            if (delay > 0 && delay <= kMaxMissDelay) env_->SetIntField(minecraft_, missDelay_, 0);
        }

        bool PublishGameState() {
            jobject    screen = env_->GetObjectField(minecraft_, screen_);
            const bool inMenu = screen != nullptr;
            const bool inContainer =
                inMenu && (!containerScreenClass_ || env_->IsInstanceOf(screen, containerScreenClass_));

            jobject player   = env_->GetObjectField(minecraft_, player_);
            jint    heldItem = gamelink::kUnknownItem;
            if (player) {
                if (jobject inventory = ReadObject(player, inventory_, names_->inventory))
                    heldItem = HeldItemId(inventory);
            }

            bool    lookingAtBlock = false;
            jobject aimedPlayer    = nullptr;
            if (jobject hit = env_->GetObjectField(minecraft_, mouseOver_)) {
                if (jobject type = ReadObject(hit, hitType_, names_->hitType)) {
                    lookingAtBlock = env_->CallIntMethod(type, ordinal_) == kBlockHitOrdinal;
                    if (Failed(env_)) lookingAtBlock = false;
                }
                if (playerClass_) {
                    jobject entity = ReadObject(hit, entityHit_, names_->entityHit);
                    if (entity && env_->IsInstanceOf(entity, playerClass_)) aimedPlayer = entity;
                }
            }
            aimingAtPlayer_ = aimedPlayer != nullptr;
            TrackCombat(player, aimedPlayer);
            PublishServer();

            channel_.gamePid         = payload::ProcessId();
            channel_.inMenu          = inMenu ? 1u : 0u;
            channel_.inContainer     = inContainer ? 1u : 0u;
            channel_.heldItemId      = heldItem;
            channel_.lookingAtBlock  = lookingAtBlock ? 1u : 0u;
            channel_.lookingAtPlayer = aimedPlayer ? 1u : 0u;
            channel_.pingMs          = ReadPing(player);
            channel_.stateTick       = TickMs();
            return !inMenu;
        }

        void TrackCombat(jobject player, jobject aimedPlayer) {
            const double now = NowMs();
            if (aimedPlayer) {
                if (!target_ || !env_->IsSameObject(target_, aimedPlayer)) {
                    if (target_) env_->DeleteGlobalRef(target_);
                    target_           = env_->NewGlobalRef(aimedPlayer);
                    targetHurtTime_   = target_ ? ReadInt(target_, hurtTime_, names_->hurtTime, 0) : 0;
                    channel_.targetId = target_ ? ReadInt(target_, entityId_, names_->entityId, gamelink::kNoTarget)
                                                : gamelink::kNoTarget;
                }
                targetSeenAt_ = now;
            } else if (target_ && now - targetSeenAt_ > kTargetMemoryMs) {
                env_->DeleteGlobalRef(target_);
                target_           = nullptr;
                channel_.targetId = gamelink::kNoTarget;
            }

            if (target_) {
                const jint hurt = ReadInt(target_, hurtTime_, names_->hurtTime, 0);
                if (hurt > targetHurtTime_) {
                    channel_.targetHurtAtUs = ToMicroseconds(now);
                    channel_.targetHurts.fetch_add(1, std::memory_order_release);
                }
                targetHurtTime_ = hurt;
            }
            if (player) {
                const jint hurt = ReadInt(player, hurtTime_, names_->hurtTime, 0);
                if (hurt > selfHurtTime_) {
                    channel_.selfHurtAtUs = ToMicroseconds(now);
                    channel_.selfHurts.fetch_add(1, std::memory_order_release);
                    OnSelfHurt(now);
                }
                selfHurtTime_ = hurt;
            }
        }

        jint ReadPing(jobject player) {
            if (!player || !playerInfoField_ || !env_->IsInstanceOf(player, clientPlayerClass_)) return 0;
            jobject info = env_->GetObjectField(player, playerInfoField_);
            if (!info && playerInfoGetter_ && TickMs() >= nextPlayerInfoCall_) {
                nextPlayerInfoCall_ = TickMs() + kPlayerInfoRetryMs;
                info                = env_->CallObjectMethod(player, playerInfoGetter_);
                if (Failed(env_)) info = nullptr;
            }
            if (!info || !env_->IsInstanceOf(info, playerInfoClass_)) return 0;
            return env_->GetIntField(info, responseTime_);
        }

        void PublishServer() {
            if (!serverGetter_ || TickMs() < nextServerPoll_) return;
            nextServerPoll_ = TickMs() + kServerPollMs;
            std::string address;
            if (jobject server = env_->CallObjectMethod(minecraft_, serverGetter_); !Failed(env_) && server)
                address = ReadString(static_cast<jstring>(env_->GetObjectField(server, serverAddress_)));
            if (address.size() >= gamelink::kServerAddressSize) address.clear();
            if (serverPublished_ && address == server_) return;

            channel_.serverRevision.fetch_or(1, std::memory_order_acq_rel);
            for (size_t i = 0; i <= address.size(); ++i)
                channel_.serverAddress[i].store(i < address.size() ? address[i] : '\0', std::memory_order_release);
            channel_.serverRevision.fetch_add(1, std::memory_order_acq_rel);
            server_          = address;
            serverPublished_ = true;
        }

        std::string ReadString(jstring text) {
            const char* utf = text ? env_->GetStringUTFChars(text, nullptr) : nullptr;
            if (!utf) return {};
            std::string value = utf;
            env_->ReleaseStringUTFChars(text, utf);
            return value;
        }

        void DriveKeys(double now) {
            jobject player = env_->GetObjectField(minecraft_, player_);
            if (!player) {
                ReleaseKeys();
                return;
            }
            UpdateTap(player, now);
            UpdateSprintHold(now);
            UpdateJumpReset(player, now);
            StrikeBack(now);
        }

        void ReleaseKeys() {
            if (!keys_.pressed) return;
            if (tapPhase_ == TapPhase::Released) RestoreKey(keys_.forward);
            tapPhase_ = TapPhase::Idle;
            if (sprintHoldUntilMs_ > 0.0) EndSprintHold();
            if (jumpUntilMs_ > 0.0) EndJumpReset();
            jumpArmedUntilMs_ = 0.0;
            strikeUntilMs_    = 0.0;
        }

        void OnSelfHurt(double now) {
            selfHurtAtMs_ = now;
            if (tapPhase_ == TapPhase::Released) {
                if (stoppedPolls_ >= kStoppedPolls) {
                    EndTap(now);
                } else {
                    RestoreKey(keys_.forward);
                    tapPhase_ = TapPhase::Waiting;
                }
            }
            if (channel_.strikeBack != 0) strikeUntilMs_ = now + kStrikeBackMs;
            if (channel_.jumpReset != 0) jumpArmedUntilMs_ = now + kKnockbackWaitMs;
        }

        void UpdateTap(jobject player, double now) {
            TakeTapRequest();
            if (tapPhase_ == TapPhase::Waiting) StartTap(now);
            if (tapPhase_ != TapPhase::Released) return;

            SetPressed(keys_.forward, false);
            stoppedPolls_      = IsSprinting(player) ? 0 : stoppedPolls_ + 1;
            const bool stopped = stoppedPolls_ >= kStoppedPolls || now - tapStartedAtMs_ >= kLongestStopMs;
            if (stopped && (now >= tapUntilMs_ || !TargetTooClose())) EndTap(now);
        }

        void TakeTapRequest() {
            const uint64_t from = channel_.tapFromUs;
            if (channel_.tap == static_cast<uint32_t>(gamelink::Tap::None) || from == takenTapFromUs_) return;
            if (tapPhase_ == TapPhase::Released) return;
            takenTapFromUs_ = from;
            tapFromMs_      = static_cast<double>(from) / kMicrosecondsPerMs;
            tapUntilMs_     = static_cast<double>(channel_.tapUntilUs) / kMicrosecondsPerMs;
            tapPhase_       = TapPhase::Waiting;
        }

        void StartTap(double now) {
            if (now > tapFromMs_ + kTapStartLimitMs) {
                tapPhase_ = TapPhase::Idle;
                return;
            }
            if (now < std::max(tapFromMs_, selfHurtAtMs_ + kHurtPauseMs)) return;
            tapPhase_       = PhysicallyDown(keys_.forward) ? TapPhase::Released : TapPhase::Idle;
            tapStartedAtMs_ = now;
            stoppedPolls_   = 0;
        }

        bool IsSprinting(jobject player) {
            if (!isSprinting_) return true;
            const jboolean sprinting = env_->CallBooleanMethod(player, isSprinting_);
            return !Failed(env_) && sprinting == JNI_TRUE;
        }

        void EndTap(double now) {
            RestoreKey(keys_.forward);
            tapPhase_     = TapPhase::Idle;
            tapEndedAtMs_ = now;
            if (sprintHoldUntilMs_ > 0.0 || env_->GetBooleanField(keys_.sprint, keys_.pressed) == JNI_FALSE)
                sprintHoldUntilMs_ = now + kSprintHoldMs;
        }

        void UpdateSprintHold(double now) {
            if (sprintHoldUntilMs_ <= 0.0) return;
            if (now >= sprintHoldUntilMs_ || !PhysicallyDown(keys_.forward))
                EndSprintHold();
            else
                SetPressed(keys_.sprint, true);
        }

        void EndSprintHold() {
            RestoreKey(keys_.sprint);
            sprintHoldUntilMs_ = 0.0;
        }

        void StrikeBack(double now) {
            if (now >= strikeUntilMs_ || channel_.strikeBack == 0 || !aimingAtPlayer_) return;
            if (env_->GetIntField(keys_.attack, keys_.pressTime) == 0)
                env_->SetIntField(keys_.attack, keys_.pressTime, 1);
        }

        bool TargetTooClose() {
            const double distance = TargetDistance();
            return distance >= 0.0 && distance < kTapRangeBlocks;
        }

        double TargetDistance() {
            if (!posX_ || !posZ_ || !target_) return -1.0;
            jobject player = env_->GetObjectField(minecraft_, player_);
            if (!player) return -1.0;
            const double dx = env_->GetDoubleField(player, posX_) - env_->GetDoubleField(target_, posX_);
            const double dz = env_->GetDoubleField(player, posZ_) - env_->GetDoubleField(target_, posZ_);
            return std::hypot(dx, dz);
        }

        void RestoreKey(jobject key) { SetPressed(key, inGame_ && PhysicallyDown(key)); }

        void SetPressed(jobject key, bool pressed) {
            env_->SetBooleanField(key, keys_.pressed, pressed ? JNI_TRUE : JNI_FALSE);
        }

        bool PhysicallyDown(jobject key) {
            const jint code = env_->GetIntField(key, keys_.code);
            jboolean   down = JNI_FALSE;
            if (code > 0)
                down = env_->CallStaticBooleanMethod(keys_.keyboard, keys_.isKeyDown, code);
            else if (code < 0)
                down = env_->CallStaticBooleanMethod(keys_.mouse, keys_.isButtonDown, code + kMouseKeyOffset);
            return !Failed(env_) && down == JNI_TRUE;
        }

        bool ResolveKeys() {
            if (TickMs() < nextKeysResolve_ || !loader_) return false;
            nextKeysResolve_ = TickMs() + kResolveRetryMs;

            jobject settings = ReadObject(minecraft_, gameSettings_, names_->gameSettings);
            if (!settings) return false;
            jobject forward  = ReadObject(settings, forwardKey_, names_->forwardKey);
            jobject jump     = ReadObject(settings, jumpKey_, names_->jumpKey);
            jobject sprint   = ReadObject(settings, sprintKey_, names_->sprintKey);
            jobject attack   = ReadObject(settings, attackKey_, names_->attackKey);
            jclass  keyboard = LoadGameClass(loader_, "org.lwjgl.input.Keyboard");
            jclass  mouse    = LoadGameClass(loader_, "org.lwjgl.input.Mouse");
            if (!forward || !jump || !sprint || !attack || !keyboard || !mouse) return false;

            jclass    binding      = env_->GetObjectClass(forward);
            jfieldID  pressed      = FindField(binding, names_->keyPressed);
            jfieldID  code         = FindField(binding, names_->keyCode);
            jfieldID  pressTime    = FindField(binding, names_->keyPressTime);
            jmethodID isKeyDown    = env_->GetStaticMethodID(keyboard, "isKeyDown", "(I)Z");
            jmethodID isButtonDown = env_->GetStaticMethodID(mouse, "isButtonDown", "(I)Z");
            if (Failed(env_) || !pressed || !code || !pressTime || !isKeyDown || !isButtonDown) return false;

            const Keys keys{env_->NewGlobalRef(forward),
                            env_->NewGlobalRef(jump),
                            env_->NewGlobalRef(sprint),
                            env_->NewGlobalRef(attack),
                            static_cast<jclass>(env_->NewGlobalRef(keyboard)),
                            static_cast<jclass>(env_->NewGlobalRef(mouse)),
                            pressed,
                            code,
                            pressTime,
                            isKeyDown,
                            isButtonDown};
            if (!keys.forward || !keys.jump || !keys.sprint || !keys.attack || !keys.keyboard || !keys.mouse) {
                DeleteRefs(keys);
                return false;
            }
            keys_ = keys;
            return true;
        }

        void UpdateJumpReset(jobject player, double now) {
            if (jumpUntilMs_ > 0.0 && now >= jumpUntilMs_) EndJumpReset();
            if (jumpArmedUntilMs_ <= 0.0) return;
            if (now >= jumpArmedUntilMs_) {
                jumpArmedUntilMs_ = 0.0;
                return;
            }
            if (!KnockbackPending(player)) return;
            jumpArmedUntilMs_ = 0.0;
            if (CanJumpReset(player, now)) {
                SetPressed(keys_.jump, true);
                jumpUntilMs_ = now + kJumpHoldMs;
            }
        }

        bool KnockbackPending(jobject player) {
            const bool packetsWaitForTheTick = !playerInfoClass_;
            if (packetsWaitForTheTick || !onGround_ || !motionY_) return true;
            return env_->GetBooleanField(player, onGround_) == JNI_TRUE &&
                   env_->GetDoubleField(player, motionY_) > kKnockbackMinMotionY;
        }

        bool CanJumpReset(jobject player, double now) {
            if (!onGround_ || !isSprinting_ || now - targetSeenAt_ > kJumpAimMemoryMs) return false;
            const double distance = TargetDistance();
            if (distance < 0.0 || distance > kJumpResetRangeBlocks) return false;
            return env_->GetBooleanField(player, onGround_) == JNI_TRUE &&
                   (IsSprinting(player) || SprintReturns(now)) && !PhysicallyDown(keys_.jump);
        }

        bool SprintReturns(double now) {
            return now - tapEndedAtMs_ < kSprintReturnMs && PhysicallyDown(keys_.forward);
        }

        void EndJumpReset() {
            RestoreKey(keys_.jump);
            jumpUntilMs_ = 0.0;
        }

        void DeleteRefs(const Keys& keys) {
            for (jobject ref : {keys.forward, keys.jump, keys.sprint, keys.attack, static_cast<jobject>(keys.keyboard),
                                static_cast<jobject>(keys.mouse)})
                if (ref) env_->DeleteGlobalRef(ref);
        }

        static uint64_t ToMicroseconds(double ms) { return static_cast<uint64_t>(ms * kMicrosecondsPerMs); }

        jint ReadInt(jobject owner, LazyField& field, const char* name, jint fallback) {
            return Resolved(field, owner, name) ? env_->GetIntField(owner, field.id) : fallback;
        }

        jint HeldItemId(jobject inventory) {
            if (!Resolved(currentItem_, inventory, names_->currentItem)) return gamelink::kUnknownItem;
            const jint slot = env_->GetIntField(inventory, currentItem_.id);
            if (slot < 0 || slot >= kHotbarSize) return gamelink::kUnknownItem;

            auto* stacks = static_cast<jobjectArray>(ReadObject(inventory, mainInventory_, names_->mainInventory));
            if (!stacks || slot >= env_->GetArrayLength(stacks)) return gamelink::kUnknownItem;
            jobject stack = env_->GetObjectArrayElement(stacks, slot);
            if (Failed(env_)) return gamelink::kUnknownItem;
            if (!stack) return gamelink::kEmptyHand;

            jobject item = ReadObject(stack, stackItem_, names_->stackItem);
            if (!item) item = ReadObject(stack, olderStackItem_, kOlderMcpStackItem);
            if (!item || !ResolvedItemIdMethod(item)) return gamelink::kUnknownItem;
            const jint id = env_->CallStaticIntMethod(itemClass_, itemIdMethod_, item);
            return Failed(env_) ? gamelink::kUnknownItem : id;
        }

        bool ResolvedItemIdMethod(jobject item) {
            if (itemIdMethod_ || itemIdMissing_) return itemIdMethod_ != nullptr;
            itemIdMissing_ = true;

            jclass itemBase = env_->GetObjectClass(item);
            for (jclass parent = env_->GetSuperclass(itemBase); parent && env_->GetSuperclass(parent);
                 parent        = env_->GetSuperclass(itemBase))
                itemBase = parent;

            jstring      name       = env_->NewStringUTF(names_->itemIdMethod);
            jobjectArray parameters = env_->NewObjectArray(1, classClass_, itemBase);
            if (Failed(env_) || !name || !parameters) return false;
            jobject method = env_->CallObjectMethod(itemBase, getDeclaredMethod_, name, parameters);
            if (Failed(env_) || !method) return false;

            itemClass_     = static_cast<jclass>(env_->NewGlobalRef(itemBase));
            itemIdMethod_  = env_->FromReflectedMethod(method);
            itemIdMissing_ = !itemClass_ || !itemIdMethod_;
            return !itemIdMissing_;
        }

        bool Resolved(LazyField& field, jobject owner, const char* name) {
            if (!field.id && !field.missing) {
                field.id      = FindField(env_->GetObjectClass(owner), name);
                field.missing = !field.id;
            }
            return field.id != nullptr;
        }

        jobject ReadObject(jobject owner, LazyField& field, const char* name) {
            return Resolved(field, owner, name) ? env_->GetObjectField(owner, field.id) : nullptr;
        }

        jfieldID FindField(jclass owner, const char* name) {
            jstring fieldName = env_->NewStringUTF(name);
            if (Failed(env_) || !fieldName) return nullptr;
            for (jclass cls = owner; cls; cls = env_->GetSuperclass(cls)) {
                jobject field = env_->CallObjectMethod(cls, getDeclaredField_, fieldName);
                if (!Failed(env_) && field) return env_->FromReflectedField(field);
            }
            return nullptr;
        }

        bool Attach() {
            JavaVM* vm = payload::FindJavaVM();
            if (!vm) return false;

            char             name[] = "JAAJ Game Link";
            JavaVMAttachArgs args{JNI_VERSION_1_6, name, nullptr};
            if (vm->AttachCurrentThreadAsDaemon(reinterpret_cast<void**>(&env_), &args) != JNI_OK) {
                env_ = nullptr;
                return false;
            }
            vm_ = vm;
            return true;
        }

        bool LoadReflection() {
            jclass classClass = env_->FindClass("java/lang/Class");
            jclass enumClass  = env_->FindClass("java/lang/Enum");
            if (Failed(env_) || !classClass || !enumClass) return false;
            forName_ = env_->GetStaticMethodID(classClass, "forName",
                                               "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;");
            getDeclaredField_ =
                env_->GetMethodID(classClass, "getDeclaredField", "(Ljava/lang/String;)Ljava/lang/reflect/Field;");
            getDeclaredMethod_ = env_->GetMethodID(classClass, "getDeclaredMethod",
                                                   "(Ljava/lang/String;[Ljava/lang/Class;)Ljava/lang/reflect/Method;");
            ordinal_           = env_->GetMethodID(enumClass, "ordinal", "()I");
            classClass_        = static_cast<jclass>(env_->NewGlobalRef(classClass));
            return !Failed(env_) && forName_ && getDeclaredField_ && getDeclaredMethod_ && ordinal_ && classClass_;
        }

        void TryResolve() {
            if (!env_ && !Attach()) return;
            if (env_->PushLocalFrame(kLocalFrameSize) != JNI_OK) {
                Failed(env_);
                return;
            }
            const Resolve result = (classClass_ || LoadReflection()) ? ResolveMinecraft() : Resolve::Retry;
            env_->PopLocalFrame(nullptr);

            if (result == Resolve::Found)
                SetStatus(gamelink::Status::Active);
            else if (result == Resolve::Unsupported) {
                unsupported_ = true;
                SetStatus(gamelink::Status::Unsupported);
            }
        }

        jobject FindGameClassLoader() {
            JNIEnv* env         = env_;
            jclass  threadClass = env->FindClass("java/lang/Thread");
            jclass  mapClass    = env->FindClass("java/util/Map");
            jclass  setClass    = env->FindClass("java/util/Set");
            if (Failed(env) || !threadClass || !mapClass || !setClass) return nullptr;

            jmethodID allThreads = env->GetStaticMethodID(threadClass, "getAllStackTraces", "()Ljava/util/Map;");
            jmethodID keySet     = env->GetMethodID(mapClass, "keySet", "()Ljava/util/Set;");
            jmethodID toArray    = env->GetMethodID(setClass, "toArray", "()[Ljava/lang/Object;");
            jmethodID getName    = env->GetMethodID(threadClass, "getName", "()Ljava/lang/String;");
            jmethodID getLoader  = env->GetMethodID(threadClass, "getContextClassLoader", "()Ljava/lang/ClassLoader;");
            if (Failed(env)) return nullptr;

            jobject map = env->CallStaticObjectMethod(threadClass, allThreads);
            if (Failed(env) || !map) return nullptr;
            jobject keys = env->CallObjectMethod(map, keySet);
            if (Failed(env) || !keys) return nullptr;
            auto* threads = static_cast<jobjectArray>(env->CallObjectMethod(keys, toArray));
            if (Failed(env) || !threads) return nullptr;

            const jsize count = env->GetArrayLength(threads);
            for (jsize i = 0; i < count; ++i) {
                jobject thread = env->GetObjectArrayElement(threads, i);
                if (!thread) continue;
                if (!IsGameThread(thread, getName)) {
                    env->DeleteLocalRef(thread);
                    continue;
                }
                jobject loader = env->CallObjectMethod(thread, getLoader);
                return Failed(env) ? nullptr : loader;
            }
            return nullptr;
        }

        bool IsGameThread(jobject thread, jmethodID getName) {
            JNIEnv* env    = env_;
            auto*   name   = static_cast<jstring>(env->CallObjectMethod(thread, getName));
            bool    isGame = false;
            if (!Failed(env) && name) {
                const char* utf = env->GetStringUTFChars(name, nullptr);
                isGame          = utf && std::strcmp(utf, kGameThreadName) == 0;
                if (utf) env->ReleaseStringUTFChars(name, utf);
            }
            if (name) env->DeleteLocalRef(name);
            return isGame;
        }

        jclass LoadGameClass(jobject loader, const char* name) {
            jstring className = env_->NewStringUTF(name);
            if (Failed(env_) || !className) return nullptr;
            auto* cls =
                static_cast<jclass>(env_->CallStaticObjectMethod(classClass_, forName_, className, JNI_FALSE, loader));
            return Failed(env_) ? nullptr : cls;
        }

        void ResolvePositions(jobject loader, const GameNames& names) {
            jclass entity = LoadGameClass(loader, names.entityClass);
            if (!entity) return;
            jfieldID posX = FindField(entity, names.posX);
            jfieldID posZ = FindField(entity, names.posZ);
            if (!posX || !posZ) return;
            posX_        = posX;
            posZ_        = posZ;
            entityId_.id = FindField(entity, names.entityId);
            onGround_    = FindField(entity, names.onGround);
            motionY_     = FindField(entity, names.motionY);
            isSprinting_ = env_->GetMethodID(entity, names.isSprinting, "()Z");
            if (Failed(env_)) isSprinting_ = nullptr;
        }

        void ResolveServer(jobject loader, jclass gameClass, const GameNames& names) {
            jclass server = LoadGameClass(loader, names.serverClass);
            if (!server) return;
            jmethodID getter = env_->GetMethodID(gameClass, names.serverGetter, GetterOf(names.serverClass).c_str());
            if (Failed(env_) || !getter) return;
            serverAddress_ = FindField(server, names.serverAddress);
            if (serverAddress_) serverGetter_ = getter;
        }

        static std::string GetterOf(std::string type) {
            std::ranges::replace(type, '.', '/');
            return "()L" + type + ";";
        }

        void ResolvePing(jobject loader, const GameNames& names) {
            jclass clientPlayer = LoadGameClass(loader, names.clientPlayerClass);
            jclass info         = LoadGameClass(loader, names.playerInfoClass);
            if (!clientPlayer || !info) return;
            jfieldID field        = FindField(clientPlayer, names.playerInfo);
            jfieldID responseTime = FindField(info, names.responseTime);
            if (!field || !responseTime) return;

            jmethodID getter =
                env_->GetMethodID(clientPlayer, names.playerInfoGetter, GetterOf(names.playerInfoClass).c_str());
            if (Failed(env_)) getter = nullptr;

            clientPlayerClass_ = static_cast<jclass>(env_->NewGlobalRef(clientPlayer));
            playerInfoClass_   = static_cast<jclass>(env_->NewGlobalRef(info));
            if (!clientPlayerClass_ || !playerInfoClass_) return;
            playerInfoField_  = field;
            responseTime_     = responseTime;
            playerInfoGetter_ = getter;
        }

        Resolve ResolveMinecraft() {
            jobject loader = FindGameClassLoader();
            if (!loader) return Resolve::Retry;

            for (const GameNames& names : kKnownNames) {
                jclass gameClass = LoadGameClass(loader, names.minecraftClass);
                if (!gameClass) continue;

                jfieldID instance  = FindField(gameClass, names.instance);
                jfieldID missDelay = FindField(gameClass, names.missDelay);
                jfieldID player    = FindField(gameClass, names.player);
                jfieldID screen    = FindField(gameClass, names.screen);
                jfieldID mouseOver = FindField(gameClass, names.mouseOver);
                if (!instance || !missDelay || !player || !screen || !mouseOver) continue;

                jobject minecraft = env_->GetStaticObjectField(gameClass, instance);
                if (Failed(env_) || !minecraft) return Resolve::Retry;

                minecraft_ = env_->NewGlobalRef(minecraft);
                if (!minecraft_) return Resolve::Retry;
                names_            = &names;
                loader_           = env_->NewGlobalRef(loader);
                channel_.targetId = gamelink::kNoTarget;
                missDelay_        = missDelay;
                player_           = player;
                screen_           = screen;
                mouseOver_        = mouseOver;
                if (jclass containerScreen = LoadGameClass(loader, names.containerScreenClass))
                    containerScreenClass_ = static_cast<jclass>(env_->NewGlobalRef(containerScreen));
                if (jclass playerClass = LoadGameClass(loader, names.playerClass))
                    playerClass_ = static_cast<jclass>(env_->NewGlobalRef(playerClass));
                ResolvePing(loader, names);
                ResolvePositions(loader, names);
                ResolveServer(loader, gameClass, names);
                return Resolve::Found;
            }
            return Resolve::Unsupported;
        }

        gamelink::Channel& channel_;
        JavaVM*            vm_                   = nullptr;
        JNIEnv*            env_                  = nullptr;
        jclass             classClass_           = nullptr;
        jmethodID          forName_              = nullptr;
        jmethodID          getDeclaredField_     = nullptr;
        jmethodID          getDeclaredMethod_    = nullptr;
        jmethodID          ordinal_              = nullptr;
        jclass             itemClass_            = nullptr;
        jmethodID          itemIdMethod_         = nullptr;
        bool               itemIdMissing_        = false;
        jclass             containerScreenClass_ = nullptr;
        jclass             playerClass_          = nullptr;
        jclass             clientPlayerClass_    = nullptr;
        jclass             playerInfoClass_      = nullptr;
        jfieldID           playerInfoField_      = nullptr;
        jfieldID           responseTime_         = nullptr;
        jmethodID          playerInfoGetter_     = nullptr;
        uint64_t           nextPlayerInfoCall_   = 0;
        jmethodID          serverGetter_         = nullptr;
        jfieldID           serverAddress_        = nullptr;
        uint64_t           nextServerPoll_       = 0;
        bool               serverPublished_      = false;
        std::string        server_;
        jobject            minecraft_ = nullptr;
        const GameNames*   names_     = nullptr;
        jfieldID           missDelay_ = nullptr;
        jfieldID           player_    = nullptr;
        jfieldID           screen_    = nullptr;
        jfieldID           mouseOver_ = nullptr;
        jobject            loader_    = nullptr;
        Keys               keys_;
        jfieldID           posX_        = nullptr;
        jfieldID           posZ_        = nullptr;
        jfieldID           onGround_    = nullptr;
        jfieldID           motionY_     = nullptr;
        jmethodID          isSprinting_ = nullptr;
        double             jumpUntilMs_ = 0.0;
        LazyField          jumpKey_;
        LazyField          gameSettings_;
        LazyField          forwardKey_;
        LazyField          sprintKey_;
        LazyField          attackKey_;
        uint64_t           nextKeysResolve_   = 0;
        TapPhase           tapPhase_          = TapPhase::Idle;
        uint64_t           takenTapFromUs_    = 0;
        double             tapFromMs_         = 0.0;
        double             tapUntilMs_        = 0.0;
        double             tapStartedAtMs_    = 0.0;
        double             tapEndedAtMs_      = -1e9;
        int                stoppedPolls_      = 0;
        double             sprintHoldUntilMs_ = 0.0;
        double             selfHurtAtMs_      = -1e9;
        double             jumpArmedUntilMs_  = 0.0;
        double             strikeUntilMs_     = 0.0;
        bool               aimingAtPlayer_    = false;
        bool               inGame_            = false;
        LazyField          inventory_;
        LazyField          currentItem_;
        LazyField          mainInventory_;
        LazyField          stackItem_;
        LazyField          olderStackItem_;
        LazyField          hitType_;
        LazyField          entityHit_;
        LazyField          hurtTime_;
        LazyField          entityId_;
        jobject            target_         = nullptr;
        double             targetSeenAt_   = 0.0;
        jint               targetHurtTime_ = 0;
        jint               selfHurtTime_   = 0;
        bool               unsupported_    = false;
    };
}

namespace payload {
    void RunSession(gamelink::Channel& channel) {
        Session session(channel);
        session.Run();
    }
}
