/*
 * SPDX-FileCopyrightText: 2021-2021 CSSlayer <wengxt@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 */
#include "testdir.h"
#include "testfrontend_public.h"
#include <cstdlib>
#include <fcitx-config/rawconfig.h>
#include <fcitx-utils/eventdispatcher.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/log.h>
#include <fcitx-utils/macros.h>
#include <fcitx-utils/testing.h>
#include <fcitx/addonmanager.h>
#include <fcitx/candidatelist.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputmethodgroup.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <string>

using namespace fcitx;

void setup(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);

        auto defaultGroup = instance->inputMethodManager().currentGroup();
        defaultGroup.inputMethodList().clear();
        defaultGroup.inputMethodList().push_back(InputMethodGroupItem("anthy"));
        defaultGroup.setDefaultInputMethod("");
        instance->inputMethodManager().setGroup(defaultGroup);
    });
}

void testSpace(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/SpaceType", "Wide");
        anthy->setConfig(config);

        testfrontend->call<ITestFrontend::pushCommitExpectation>("　");
        FCITX_ASSERT(testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("space"), false));

        config.setValueByPath("General/SpaceType", "Half");
        anthy->setConfig(config);

        FCITX_ASSERT(!testfrontend->call<ITestFrontend::sendKeyEvent>(
            uuid, Key("space"), false));
    });
}

void testNicola(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Nicola");
        anthy->setConfig(config);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Muhenkan"),
                                                    false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("a"), true);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Muhenkan"),
                                                    true);
    });
}

bool hasCandidate(InputContext *ic, std::string_view expected) {
    auto candList = ic->inputPanel().candidateList();
    if (!candList) {
        return false;
    }
    for (int i = 0; i < candList->size(); i++) {
        if (candList->candidate(i).text().toString() == expected) {
            return true;
        }
    }
    return false;
}

bool hasAnyCandidate(InputContext *ic) {
    auto candList = ic->inputPanel().candidateList();
    return candList && !candList->empty();
}

void sendKey(AddonInstance *testfrontend, const ICUUID &uuid, const Key &key,
             bool release = true) {
    testfrontend->call<ITestFrontend::keyEvent>(uuid, key, false);
    if (release) {
        testfrontend->call<ITestFrontend::keyEvent>(uuid, key, true);
    }
}

void sendText(AddonInstance *testfrontend, const ICUUID &uuid,
              std::string_view text, bool release = true) {
    for (char c : text) {
        std::string s(1, c);
        sendKey(testfrontend, uuid, Key(s.c_str()), release);
    }
}

void seedPredictionHistory(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Romaji");
        config.setValueByPath("General/InputMode", "Hiragana");
        config.setValueByPath("General/ConversionMode", "Multi segment");
        config.setValueByPath("General/PredictOnInput", "False");
        config.setValueByPath("General/LearnOnManualCommit", "True");
        anthy->setConfig(config);

        sendText(testfrontend, uuid, "niku");
        sendKey(testfrontend, uuid, Key(FcitxKey_space));
        testfrontend->call<ITestFrontend::pushCommitExpectation>("肉");
        sendKey(testfrontend, uuid, Key(FcitxKey_Return));

        sendText(testfrontend, uuid, "nihongo");
        sendKey(testfrontend, uuid, Key(FcitxKey_space));
        testfrontend->call<ITestFrontend::pushCommitExpectation>("日本語");
        sendKey(testfrontend, uuid, Key(FcitxKey_Return));

        sendText(testfrontend, uuid, "ashita");
        sendKey(testfrontend, uuid, Key(FcitxKey_space));
        testfrontend->call<ITestFrontend::pushCommitExpectation>("明日");
        sendKey(testfrontend, uuid, Key(FcitxKey_Return));
    });
}

void testPredictRomajiHiragana(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Romaji");
        config.setValueByPath("General/InputMode", "Hiragana");
        config.setValueByPath("General/ConversionMode", "Multi segment");
        config.setValueByPath("General/PredictOnInput", "True");
        anthy->setConfig(config);

        // Press-only (no key release events).
        sendText(testfrontend, uuid, "niho", /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "にほ");
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
        FCITX_ASSERT(!hasCandidate(ic, "肉"));

        // Backspace updates prediction without release event ("に" matches both
        // "日本語" and "肉").
        sendKey(testfrontend, uuid, Key(FcitxKey_BackSpace), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "に");
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
        FCITX_ASSERT(hasCandidate(ic, "肉"));

        // Convert then revert restores prediction.
        sendKey(testfrontend, uuid, Key(FcitxKey_space), /*release=*/false);
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "に");
        FCITX_ASSERT(hasCandidate(ic, "日本語"));

        // Moving caret preserves predictions.
        sendKey(testfrontend, uuid, Key(FcitxKey_Left), /*release=*/false);
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
        sendKey(testfrontend, uuid, Key(FcitxKey_Right), /*release=*/false);

        // Typing a sequence with no matching predictions clears candidates.
        sendText(testfrontend, uuid, "z", /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "にz");
        FCITX_ASSERT(!ic->inputPanel().candidateList());
    });
}

void testPredictDirectKey(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Romaji");
        config.setValueByPath("General/InputMode", "Hiragana");
        config.setValueByPath("General/ConversionMode", "Multi segment");
        config.setValueByPath("General/PredictOnInput", "True");
        config.setValueByPath("General/UseDirectKeyOnPredict", "True");
        anthy->setConfig(config);

        // UseDirectKeyOnPredict = True selects prediction with '1'.
        sendText(testfrontend, uuid, "niho", /*release=*/false);
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
        sendKey(testfrontend, uuid, Key(FcitxKey_1), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "日本語");
        testfrontend->call<ITestFrontend::pushCommitExpectation>("日本語");
        sendKey(testfrontend, uuid, Key(FcitxKey_Return), /*release=*/false);

        // UseDirectKeyOnPredict = False lets digit '1' enter preedit, while
        // clicking a prediction candidate still selects it.
        config.setValueByPath("General/UseDirectKeyOnPredict", "False");
        anthy->setConfig(config);
        sendText(testfrontend, uuid, "niho", /*release=*/false);
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
        sendKey(testfrontend, uuid, Key(FcitxKey_1), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "にほ1");
        sendKey(testfrontend, uuid, Key(FcitxKey_BackSpace), /*release=*/false);
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
        ic->inputPanel().candidateList()->candidate(0).select(ic);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "日本語");
    });
}

void testPredictKatakanaModes(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Romaji");
        config.setValueByPath("General/ConversionMode", "Multi segment");
        config.setValueByPath("General/PredictOnInput", "True");

        config.setValueByPath("General/InputMode", "Katakana");
        anthy->setConfig(config);
        sendText(testfrontend, uuid, "niho", /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "ニホ");
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);

        config.setValueByPath("General/InputMode", "Half Katakana");
        anthy->setConfig(config);
        sendText(testfrontend, uuid, "niho", /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "ﾆﾎ");
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
    });
}

void testPredictImmediateConversion(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Romaji");
        config.setValueByPath("General/InputMode", "Hiragana");
        config.setValueByPath("General/ConversionMode",
                              "Multi segment immediate");
        config.setValueByPath("General/PredictOnInput", "True");
        anthy->setConfig(config);

        sendText(testfrontend, uuid, "ni", /*release=*/false);
        FCITX_ASSERT(!ic->inputPanel().candidateList());
        sendText(testfrontend, uuid, "a", /*release=*/false);
        FCITX_ASSERT(!ic->inputPanel().candidateList());
        sendKey(testfrontend, uuid, Key(FcitxKey_BackSpace), /*release=*/false);
        FCITX_ASSERT(!ic->inputPanel().candidateList());
        sendKey(testfrontend, uuid, Key(FcitxKey_F7), /*release=*/false);
        FCITX_ASSERT(!ic->inputPanel().candidateList());
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);
        FCITX_ASSERT(hasCandidate(ic, "日本語"));

        // Re-entering realtime conversion after Escape clears stale
        // predictions (both typing and BackSpace).
        sendText(testfrontend, uuid, "ho", /*release=*/false);
        FCITX_ASSERT(!ic->inputPanel().candidateList());
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
        sendKey(testfrontend, uuid, Key(FcitxKey_BackSpace), /*release=*/false);
        FCITX_ASSERT(!ic->inputPanel().candidateList());
    });
}

void testPredictPeriodConvert(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Romaji");
        config.setValueByPath("General/InputMode", "Hiragana");
        config.setValueByPath("General/ConversionMode", "Multi segment");
        config.setValueByPath("General/PeriodBehavior", "Convert");
        config.setValueByPath("General/PredictOnInput", "True");
        anthy->setConfig(config);

        sendText(testfrontend, uuid, "ni", /*release=*/false);
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
        sendKey(testfrontend, uuid, Key(FcitxKey_period), /*release=*/false);
        FCITX_ASSERT(!ic->inputPanel().candidateList());
    });
}

void testPredictKana(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Kana");
        config.setValueByPath("General/InputMode", "Hiragana");
        config.setValueByPath("General/ConversionMode", "Multi segment");
        config.setValueByPath("General/PredictOnInput", "True");
        anthy->setConfig(config);

        sendKey(testfrontend, uuid, Key("i"), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "に");
        FCITX_ASSERT(hasCandidate(ic, "日本語"));
    });
}

void testPredictNicola(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Nicola");
        config.setValueByPath("General/InputMode", "Hiragana");
        config.setValueByPath("General/ConversionMode", "Multi segment");
        config.setValueByPath("General/PredictOnInput", "True");
        anthy->setConfig(config);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Muhenkan"),
                                                    false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("s"), false);
        // "あ" is emitted immediately on 's' press with Muhenkan held;
        // prediction must already be available without waiting for key release.
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "あ");
        FCITX_ASSERT(hasCandidate(ic, "明日"));
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("s"), true);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Muhenkan"),
                                                    true);
    });
}

void testNicolaThumbKeyDuringConversion(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Nicola");
        config.setValueByPath("General/InputMode", "Hiragana");
        config.setValueByPath("General/ConversionMode", "Multi segment");
        config.setValueByPath("General/NTriggersToShowCandWin", "1");
        config.setValueByPath("General/PredictOnInput", "False");
        anthy->setConfig(config);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Muhenkan"),
                                                    false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("s"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("s"), true);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Muhenkan"),
                                                    true);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "あ");

        sendKey(testfrontend, uuid, Key(FcitxKey_Down));
        sendKey(testfrontend, uuid, Key(FcitxKey_Down));
        auto candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        FCITX_ASSERT(candList->cursorIndex() == 1);

        // Pressing a NICOLA thumb key while converting must preserve the open
        // candidate list and cursor position.
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("space"), false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        FCITX_ASSERT(candList->cursorIndex() == 1);
    });
}

void testTriggersToShowCandWin(Instance *instance) {
    instance->eventDispatcher().schedule([instance]() {
        auto *anthy = instance->addonManager().addon("anthy", true);
        FCITX_ASSERT(anthy);
        auto *testfrontend = instance->addonManager().addon("testfrontend");
        auto uuid =
            testfrontend->call<ITestFrontend::createInputContext>("testapp");
        auto *ic = instance->inputContextManager().findByUUID(uuid);
        FCITX_ASSERT(ic);

        RawConfig config;
        config.setValueByPath("General/TypingMethod", "Romaji");
        config.setValueByPath("General/InputMode", "Hiragana");
        config.setValueByPath("General/ConversionMode", "Multi segment");
        config.setValueByPath("General/PredictOnInput", "False");

        // NTriggersToShowCandWin = 2: opens on 2nd Space, stays open on 3rd.
        config.setValueByPath("General/NTriggersToShowCandWin", "2");
        anthy->setConfig(config);
        sendText(testfrontend, uuid, "a");
        sendKey(testfrontend, uuid, Key(FcitxKey_space));
        FCITX_ASSERT(!hasAnyCandidate(ic));
        sendKey(testfrontend, uuid, Key(FcitxKey_space));
        auto candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 2);
        FCITX_ASSERT(candList->cursorIndex() == 1);
        sendKey(testfrontend, uuid, Key(FcitxKey_space));
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->cursorIndex() == 2);
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape));
        FCITX_ASSERT(!hasAnyCandidate(ic));
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape));

        // NTriggersToShowCandWin = 1: opens on 1st Space, stays open on 2nd.
        config.setValueByPath("General/NTriggersToShowCandWin", "1");
        anthy->setConfig(config);
        sendText(testfrontend, uuid, "a");
        sendKey(testfrontend, uuid, Key(FcitxKey_space));
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        FCITX_ASSERT(candList->cursorIndex() == 0);
        sendKey(testfrontend, uuid, Key(FcitxKey_space));
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->cursorIndex() == 1);
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape));
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape));

        // NTriggersToShowCandWin = 0: never opens candidate window on Space.
        config.setValueByPath("General/NTriggersToShowCandWin", "0");
        anthy->setConfig(config);
        sendText(testfrontend, uuid, "a");
        sendKey(testfrontend, uuid, Key(FcitxKey_space));
        FCITX_ASSERT(!hasAnyCandidate(ic));
        sendKey(testfrontend, uuid, Key(FcitxKey_space));
        FCITX_ASSERT(!hasAnyCandidate(ic));
    });
}

int main() {
    setupTestingEnvironment(TESTING_BINARY_DIR, {"bin"},
                            {TESTING_BINARY_DIR "/test"});
    setenv("HOME", "/Invalid/Path", 1);
    setenv("XDG_CONFIG_HOME", "/Invalid/Path", 1);
    // fcitx::Log::setLogRule("default=5,table=5,libime-table=5");
    char arg0[] = "testanthy";
    char arg1[] = "--disable=all";
    char arg2[] = "--enable=testim,testfrontend,anthy,testui";
    char *argv[] = {arg0, arg1, arg2};
    fcitx::Log::setLogRule("default=5,anthy=5");
    Instance instance(FCITX_ARRAY_SIZE(argv), argv);
    instance.addonManager().registerDefaultLoader(nullptr);
    setup(&instance);
    testSpace(&instance);
    testNicola(&instance);
    seedPredictionHistory(&instance);
    testPredictRomajiHiragana(&instance);
    testPredictDirectKey(&instance);
    testPredictKatakanaModes(&instance);
    testPredictImmediateConversion(&instance);
    testPredictPeriodConvert(&instance);
    testPredictKana(&instance);
    testPredictNicola(&instance);
    testNicolaThumbKeyDuringConversion(&instance);
    testTriggersToShowCandWin(&instance);
    instance.eventDispatcher().schedule([&instance]() { instance.exit(); });
    instance.exec();

    return 0;
}
