#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <deque>
using namespace geode::prelude;

static PlayerObject* g_ghost = nullptr;
static bool g_ghostDied = false;
struct Pending { int ticks; bool down; };
static std::deque<Pending> g_queue;   // delayed inputs, in order

static CCLabelBMFont* g_label = nullptr;

static void clearState() { g_queue.clear(); }

class $modify(SimPlayLayer, PlayLayer) {
    void destroyPlayer(PlayerObject* p, GameObject* obj) {
        if (p == g_ghost && g_ghost) { g_ghostDied = true; return; }
        PlayLayer::destroyPlayer(p, obj);
    }
    void resetLevel() { clearState(); PlayLayer::resetLevel(); }
    void onQuit() { clearState(); g_ghost = nullptr; g_label = nullptr; PlayLayer::onQuit(); }
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        g_ghost = PlayerObject::create(1, 1, this, m_objectLayer, true);
        g_ghost->setVisible(false);
        m_objectLayer->addChild(g_ghost);
        g_label = CCLabelBMFont::create("Early Click on", "bigFont.fnt");
        g_label->setAnchorPoint({0.f, 0.f});
        g_label->setPosition({5.f, 5.f});
        g_label->setScale(0.35f);
        this->addChild(g_label, 1000);
    }
};

class $modify(SimLayer, GJBaseGameLayer) {
    // Ticks survived if the new input is applied after `delay` ticks.
    int survival(PlayerObject* real, bool down, int delay, int lookahead) {
        auto g = g_ghost;
        g->copyAttributes(real);
        g->setPosition(real->getPosition());
#define COPY(f) g->f = real->f
        COPY(m_isShip); COPY(m_isBird); COPY(m_isBall); COPY(m_isDart);
        COPY(m_isRobot); COPY(m_isSpider); COPY(m_isSwing);
        COPY(m_yVelocity); COPY(m_isUpsideDown); COPY(m_isOnGround);
        COPY(m_vehicleSize); COPY(m_playerSpeed); COPY(m_gravityMod);
        COPY(m_isGoingLeft); COPY(m_isSideways);
#undef COPY
        g->m_isDead = false;
        // start from what the real player is currently holding
        if (real->m_holdingButtons[1]) g->pushButton(PlayerButton::Jump);
        else g->releaseButton(PlayerButton::Jump);
        g_ghostDied = false;

        auto apply = [g](bool d) {
            if (d) g->pushButton(PlayerButton::Jump);
            else g->releaseButton(PlayerButton::Jump);
        };
        size_t next = 0;
        int waited = 0, t = 0;
        for (; t < lookahead; t++) {
            // replay inputs that are already waiting
            while (next < g_queue.size() && ++waited >= g_queue[next].ticks) {
                apply(g_queue[next++].down);
                waited = 0;
            }
            if (t == delay) apply(down);
            g->update(0.25f);
            g->updateRotation(0.25f);
            this->checkCollisions(g, 0.25f, false);
            if (g_ghostDied) break;
        }
        g->releaseButton(PlayerButton::Jump);
        g->setVisible(false);
        return t;
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (!g_ghost || !m_player1 || button != 1 || !isPlayer1) {
            GJBaseGameLayer::handleButton(down, button, isPlayer1);
            return;
        }
        int window = Mod::get()->getSettingValue<int64_t>("window");
        int look = Mod::get()->getSettingValue<int64_t>("lookahead");

        // never fire before an input that is still waiting
        int earliest = 0;
        for (auto const& q : g_queue) earliest += q.ticks;

        int best = earliest;
        int bestLife = survival(m_player1, down, earliest, look);
        for (int d = earliest + 1; d <= earliest + window && bestLife < look; d++) {
            // once the input comes after the death, later delays change nothing
            if (d > bestLife) break;
            int life = survival(m_player1, down, d, look);
            if (life > bestLife) { best = d; bestLife = life; }
        }

        if (g_label) {
            auto text = fmt::format("{}: held {} frames{}", down ? "press" : "release",
                best, bestLife < look ? " (still dies)" : "");
            g_label->setString(text.c_str());
        }

        if (best == 0) GJBaseGameLayer::handleButton(down, button, isPlayer1);
        else g_queue.push_back({best - earliest, down});
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (!isHalfTick && !g_queue.empty()) {
            g_queue.front().ticks--;
            while (!g_queue.empty() && g_queue.front().ticks <= 0) {
                bool down = g_queue.front().down;
                g_queue.pop_front();
                GJBaseGameLayer::handleButton(down, 1, true);
            }
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
};
