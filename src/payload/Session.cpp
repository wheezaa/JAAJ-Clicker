#include "payload/Session.h"

#include <cstring>

#include "core/Timer.h"

namespace {
    constexpr double   kPollMs           = 2.0;
    constexpr double   kIdlePollMs       = 50.0;
    constexpr uint64_t kResolveRetryMs   = 1000;
    constexpr jint     kMaxMissDelay     = 10;
    constexpr jint     kBlockHitOrdinal  = 1;
    constexpr jint     kHotbarSize       = 9;
    constexpr double   kTargetMemoryMs   = 3000.0;
    constexpr jint     kLocalFrameSize   = 64;
    constexpr char     kGameThreadName[] = "Client thread";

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
    };

    constexpr GameNames kKnownNames[] = {
        {"net.minecraft.client.Minecraft", "net.minecraft.client.gui.inventory.GuiContainer", "field_71432_P",
         "field_71429_W", "field_71439_g", "field_71462_r", "field_71476_x", "field_71071_by", "field_70461_c",
         "field_70462_a", "field_151002_e", "func_150891_b", "field_72313_a", "field_72308_g",
         "net.minecraft.entity.player.EntityPlayer", "field_70737_aN", "field_145783_c"},
        {"net.minecraft.client.Minecraft", "net.minecraft.client.gui.inventory.GuiContainer", "theMinecraft",
         "leftClickCounter", "thePlayer", "currentScreen", "objectMouseOver", "inventory", "currentItem",
         "mainInventory", "item", "getIdFromItem", "typeOfHit", "entityHit", "net.minecraft.entity.player.EntityPlayer",
         "hurtTime", "entityId"},
        {"ave", "ayl", "S", "ag", "h", "m", "s", "bi", "c", "a", "d", "b", "a", "d", "wn", "au", "c"},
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
            if (target_) env_->DeleteGlobalRef(target_);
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
        }

    private:
        enum class Resolve { Found, Retry, Unsupported };

        void SetStatus(gamelink::Status status) { channel_.status = static_cast<uint32_t>(status); }

        bool ShouldUnload() const {
            return channel_.unload || TickMs() - channel_.heartbeat > gamelink::kHeartbeatTimeoutMs;
        }

        void Poll() {
            if (env_->PushLocalFrame(kLocalFrameSize) != JNI_OK) {
                Failed(env_);
                return;
            }
            if (channel_.noHitDelay) ClearMissDelay();
            if (payload::OwnsForeground(channel_)) PublishGameState();
            env_->PopLocalFrame(nullptr);
        }

        void ClearMissDelay() {
            const jint delay = env_->GetIntField(minecraft_, missDelay_);
            if (delay > 0 && delay <= kMaxMissDelay) env_->SetIntField(minecraft_, missDelay_, 0);
        }

        void PublishGameState() {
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
            TrackCombat(player, aimedPlayer);

            channel_.gamePid         = payload::ProcessId();
            channel_.inMenu          = inMenu ? 1u : 0u;
            channel_.inContainer     = inContainer ? 1u : 0u;
            channel_.heldItemId      = heldItem;
            channel_.lookingAtBlock  = lookingAtBlock ? 1u : 0u;
            channel_.lookingAtPlayer = aimedPlayer ? 1u : 0u;
            channel_.stateTick       = TickMs();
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
                }
                selfHurtTime_ = hurt;
            }
        }

        static uint64_t ToMicroseconds(double ms) { return static_cast<uint64_t>(ms * 1000.0); }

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
                channel_.targetId = gamelink::kNoTarget;
                missDelay_        = missDelay;
                player_           = player;
                screen_           = screen;
                mouseOver_        = mouseOver;
                if (jclass containerScreen = LoadGameClass(loader, names.containerScreenClass))
                    containerScreenClass_ = static_cast<jclass>(env_->NewGlobalRef(containerScreen));
                if (jclass playerClass = LoadGameClass(loader, names.playerClass))
                    playerClass_ = static_cast<jclass>(env_->NewGlobalRef(playerClass));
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
        jobject            minecraft_            = nullptr;
        const GameNames*   names_                = nullptr;
        jfieldID           missDelay_            = nullptr;
        jfieldID           player_               = nullptr;
        jfieldID           screen_               = nullptr;
        jfieldID           mouseOver_            = nullptr;
        LazyField          inventory_;
        LazyField          currentItem_;
        LazyField          mainInventory_;
        LazyField          stackItem_;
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
