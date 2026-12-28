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
#include <unordered_set>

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

        // NTriggersToShowCandWin = 0: shows live preview candidates while
        // typing; Space enters conversion and advances cursor; Escape reverts
        // to preview and 2nd Escape clears.
        config.setValueByPath("General/NTriggersToShowCandWin", "0");
        anthy->setConfig(config);
        sendText(testfrontend, uuid, "a", /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "あ");
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        FCITX_ASSERT(candList->cursorIndex() == -1);
        sendKey(testfrontend, uuid, Key(FcitxKey_space), /*release=*/false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        FCITX_ASSERT(candList->cursorIndex() == 0);
        sendKey(testfrontend, uuid, Key(FcitxKey_space), /*release=*/false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->cursorIndex() == 1);
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "あ");
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->cursorIndex() == -1);
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(!hasAnyCandidate(ic));
    });
}

void testPreviewLiveCandidatesAndPendingN(Instance *instance) {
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
        config.setValueByPath("General/NTriggersToShowCandWin", "0");
        config.setValueByPath("General/PredictOnInput", "False");
        anthy->setConfig(config);

        // Pending 'n' stays unconverted in preedit while candidates peek "ん".
        sendText(testfrontend, uuid, "nihon", /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "にほn");
        FCITX_ASSERT(hasCandidate(ic, "日本"));
        FCITX_ASSERT(ic->inputPanel().candidateList()->cursorIndex() == -1);

        // Typing 'a' combines with pending 'n' into "な".
        sendText(testfrontend, uuid, "a", /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "にほな");
        FCITX_ASSERT(hasAnyCandidate(ic));

        // BackSpace deletes "な" and refreshes preview candidates.
        sendKey(testfrontend, uuid, Key(FcitxKey_BackSpace), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "にほ");
        FCITX_ASSERT(hasAnyCandidate(ic));

        // Return commits unconverted reading and clears candidates.
        testfrontend->call<ITestFrontend::pushCommitExpectation>("にほ");
        sendKey(testfrontend, uuid, Key(FcitxKey_Return), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(!hasAnyCandidate(ic));
    });
}

void testPreviewSingleSegmentCommit(Instance *instance) {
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
        config.setValueByPath("General/NTriggersToShowCandWin", "0");
        config.setValueByPath("General/PredictOnInput", "False");
        anthy->setConfig(config);

        // Mouse click on single-segment preview candidate commits immediately.
        sendText(testfrontend, uuid, "nihon", /*release=*/false);
        auto candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && !candList->empty());
        int idx = -1;
        for (int i = 0; i < candList->size(); i++) {
            if (candList->candidate(i).text().toString() == "日本") {
                idx = i;
                break;
            }
        }
        FCITX_ASSERT(idx >= 0);
        testfrontend->call<ITestFrontend::pushCommitExpectation>("日本");
        candList->candidate(idx).select(ic);
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(!hasAnyCandidate(ic));

        // Direct digit key on single-segment preview candidate also commits.
        sendText(testfrontend, uuid, "nihon", /*release=*/false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && !candList->empty());
        std::string first = candList->candidate(0).text().toString();
        testfrontend->call<ITestFrontend::pushCommitExpectation>(first);
        sendKey(testfrontend, uuid, Key(FcitxKey_1), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(!hasAnyCandidate(ic));
    });
}

void testPreviewMultiSegmentFullSentence(Instance *instance) {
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
        config.setValueByPath("General/NTriggersToShowCandWin", "0");
        config.setValueByPath("General/PredictOnInput", "False");
        anthy->setConfig(config);

        // Multi-segment input prepends full-sentence candidate at index 0.
        sendText(testfrontend, uuid, "kyouhaiitenki", /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() ==
                     "きょうはいいてんき");
        auto candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        std::string fullSentence = candList->candidate(0).text().toString();
        std::string firstSeg = candList->candidate(1).text().toString();
        FCITX_ASSERT(fullSentence.size() > firstSeg.size());
        FCITX_ASSERT(fullSentence.starts_with(firstSeg));

        // Selecting index 0 via physical digit key commits entire sentence.
        testfrontend->call<ITestFrontend::pushCommitExpectation>(fullSentence);
        sendKey(testfrontend, uuid, Key(FcitxKey_1), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(!hasAnyCandidate(ic));

        // Multi-segment with trailing pending 'n' commits flushed full
        // sentence on click.
        sendText(testfrontend, uuid, "kyouhanihon", /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "きょうはにほn");
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        fullSentence = candList->candidate(0).text().toString();
        FCITX_ASSERT(fullSentence.find("日本") != std::string::npos);
        testfrontend->call<ITestFrontend::pushCommitExpectation>(fullSentence);
        candList->candidate(0).select(ic);
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(!hasAnyCandidate(ic));
    });
}

void testPreviewMultiSegmentStepSelection(Instance *instance) {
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
        config.setValueByPath("General/NTriggersToShowCandWin", "0");
        config.setValueByPath("General/PredictOnInput", "False");
        anthy->setConfig(config);

        sendText(testfrontend, uuid, "kyouhaiitenki", /*release=*/false);
        auto candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 2);
        // Pick segment 0's 2nd candidate (index 2 in preview list, since index
        // 0 is full sentence and index 1 is seg 0 cand 0).
        std::string seg0Chosen = candList->candidate(2).text().toString();
        sendKey(testfrontend, uuid, Key(FcitxKey_3), /*release=*/false);

        // No partial commit: now converting segment 1 with candidates open.
        FCITX_ASSERT(!ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(
            ic->inputPanel().preedit().toString().starts_with(seg0Chosen));
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && !candList->empty());
        FCITX_ASSERT(candList->cursorIndex() == 0);

        // Going back to segment 0 preserves the non-zero candidate choice.
        sendKey(testfrontend, uuid, Key(FcitxKey_Left), /*release=*/false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->cursorIndex() == 1);
        FCITX_ASSERT(
            ic->inputPanel().preedit().toString().starts_with(seg0Chosen));

        // Advance back to segment 1, then select remaining segments until the
        // last segment auto-commits.
        sendKey(testfrontend, uuid, Key(FcitxKey_Right), /*release=*/false);
        std::string expectedCommit = ic->inputPanel().preedit().toString();
        testfrontend->call<ITestFrontend::pushCommitExpectation>(
            expectedCommit);
        for (int step = 0; step < 5 && hasAnyCandidate(ic); step++) {
            sendKey(testfrontend, uuid, Key(FcitxKey_1), /*release=*/false);
        }
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(!hasAnyCandidate(ic));
    });
}

void testPreviewVirtualAndKeypadDigits(Instance *instance) {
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
        config.setValueByPath("General/NTriggersToShowCandWin", "0");
        config.setValueByPath("General/PredictOnInput", "False");
        config.setValueByPath("General/RomajiHalfNumber", "True");
        config.setValueByPath("General/TenKeyType", "Half");
        anthy->setConfig(config);

        sendText(testfrontend, uuid, "nihon", /*release=*/false);
        FCITX_ASSERT(hasCandidate(ic, "日本"));

        // Virtual keyboard digit enters preedit instead of selecting candidate.
        sendKey(testfrontend, uuid, Key(FcitxKey_1, KeyState::Virtual),
                /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "にほん1");
        FCITX_ASSERT(hasAnyCandidate(ic));

        // Keypad digit also enters preedit instead of selecting candidate.
        sendKey(testfrontend, uuid, Key(FcitxKey_KP_2), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "にほん12");
        FCITX_ASSERT(hasAnyCandidate(ic));

        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(!hasAnyCandidate(ic));
    });
}

void testPreviewPaging(Instance *instance) {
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
        config.setValueByPath("General/NTriggersToShowCandWin", "0");
        config.setValueByPath("General/PredictOnInput", "False");
        anthy->setConfig(config);

        sendText(testfrontend, uuid, "a", /*release=*/false);
        auto candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->toPageable());
        FCITX_ASSERT(candList->toPageable()->hasNext());
        std::string page0First = candList->candidate(0).text().toString();

        // PageDown advances page without converting preedit or moving cursor.
        sendKey(testfrontend, uuid, Key(FcitxKey_Page_Down), /*release=*/false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->toPageable()->currentPage() == 1);
        FCITX_ASSERT(candList->cursorIndex() == -1);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "あ");
        std::string page1First = candList->candidate(0).text().toString();
        FCITX_ASSERT(page1First != page0First);

        // PageUp returns to page 0.
        sendKey(testfrontend, uuid, Key(FcitxKey_Page_Up), /*release=*/false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->toPageable()->currentPage() == 0);
        FCITX_ASSERT(candList->cursorIndex() == -1);
        FCITX_ASSERT(candList->candidate(0).text().toString() == page0First);

        // PageDown then direct key '1' selects page 1's first candidate.
        sendKey(testfrontend, uuid, Key(FcitxKey_Page_Down), /*release=*/false);
        testfrontend->call<ITestFrontend::pushCommitExpectation>(page1First);
        sendKey(testfrontend, uuid, Key(FcitxKey_1), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(!hasAnyCandidate(ic));
    });
}

void testPreviewConvertToKatakanaAndNicola(Instance *instance) {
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
        config.setValueByPath("General/NTriggersToShowCandWin", "0");
        config.setValueByPath("General/PredictOnInput", "False");
        anthy->setConfig(config);

        // F7 converts to Katakana without being overwritten by auto lookup.
        sendText(testfrontend, uuid, "nihon", /*release=*/false);
        sendKey(testfrontend, uuid, Key(FcitxKey_F7), /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "ニホン");
        FCITX_ASSERT(!hasAnyCandidate(ic));
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);

        // NICOLA thumb key during conversion with NTriggersToShowCandWin = 0
        // preserves candidate list and cursor.
        config.setValueByPath("General/TypingMethod", "Nicola");
        anthy->setConfig(config);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Muhenkan"),
                                                    false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("s"), false);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("s"), true);
        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("Muhenkan"),
                                                    true);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "あ");
        FCITX_ASSERT(hasAnyCandidate(ic));

        sendKey(testfrontend, uuid, Key(FcitxKey_Down));
        sendKey(testfrontend, uuid, Key(FcitxKey_Down));
        auto candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        FCITX_ASSERT(candList->cursorIndex() == 1);

        testfrontend->call<ITestFrontend::keyEvent>(uuid, Key("space"), false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        FCITX_ASSERT(candList->cursorIndex() == 1);
    });
}

void testPreviewMergedWithPrediction(Instance *instance) {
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
        config.setValueByPath("General/NTriggersToShowCandWin", "0");
        config.setValueByPath("General/LearnOnManualCommit", "True");

        // Record baseline conversion candidates for "niho" and "ni" without
        // PredictOnInput.
        config.setValueByPath("General/PredictOnInput", "False");
        anthy->setConfig(config);
        sendText(testfrontend, uuid, "niho", /*release=*/false);
        auto candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && !candList->empty());
        std::string nihoTopConv = candList->candidate(0).text().toString();
        FCITX_ASSERT(!hasCandidate(ic, "日本語"));
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);

        sendText(testfrontend, uuid, "ni", /*release=*/false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        std::string niTopConv = candList->candidate(0).text().toString();
        std::string niSecondConv = candList->candidate(1).text().toString();
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);

        // Enable PredictOnInput together with NTriggersToShowCandWin = 0.
        config.setValueByPath("General/PredictOnInput", "True");
        anthy->setConfig(config);

        // Mid-word "niho": slot 0 stays primary conversion, followed by
        // predictions such as "日本語".
        sendText(testfrontend, uuid, "niho", /*release=*/false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        FCITX_ASSERT(candList->candidate(0).text().toString() == nihoTopConv);
        int predIdx = -1;
        for (int i = 1; i < candList->size() && i <= 3; i++) {
            if (candList->candidate(i).text().toString() == "日本語") {
                predIdx = i;
                break;
            }
        }
        FCITX_ASSERT(predIdx >= 1);

        // Selecting a merged prediction candidate commits it immediately.
        testfrontend->call<ITestFrontend::pushCommitExpectation>("日本語");
        candList->candidate(predIdx).select(ic);
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
        FCITX_ASSERT(!hasAnyCandidate(ic));

        // Pending 'n' ("nihon"): "日本" at slot 0, "日本語" right after, no
        // duplicates across all candidates.
        sendText(testfrontend, uuid, "nihon", /*release=*/false);
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == "にほn");
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 1);
        FCITX_ASSERT(candList->candidate(0).text().toString() == "日本");
        FCITX_ASSERT(candList->candidate(1).text().toString() == "日本語");
        auto *bulk = candList->toBulk();
        FCITX_ASSERT(bulk);
        std::unordered_set<std::string> seen;
        for (int i = 0; i < bulk->totalSize(); i++) {
            FCITX_ASSERT(
                seen.insert(bulk->candidateFromAll(i).text().toString())
                    .second);
        }
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);

        // Seed additional "ni*" words so "ni" has more than 3 predictions.
        for (std::string_view word : {"ningyou", "nimotsu", "ninki"}) {
            sendText(testfrontend, uuid, word, /*release=*/false);
            candList = ic->inputPanel().candidateList();
            FCITX_ASSERT(candList && !candList->empty());
            std::string chosen = candList->candidate(0).text().toString();
            testfrontend->call<ITestFrontend::pushCommitExpectation>(chosen);
            candList->candidate(0).select(ic);
        }

        // With 5+ predictions for "ni", at most 3 leading predictions are
        // placed after slot 0, so niSecondConv stays within index <= 4,
        // remaining predictions follow without duplicates.
        sendText(testfrontend, uuid, "ni", /*release=*/false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && candList->size() > 4);
        FCITX_ASSERT(candList->candidate(0).text().toString() == niTopConv);
        int secondConvIdx = -1;
        for (int i = 1; i <= 4 && i < candList->size(); i++) {
            if (candList->candidate(i).text().toString() == niSecondConv) {
                secondConvIdx = i;
                break;
            }
        }
        FCITX_ASSERT(secondConvIdx >= 1 && secondConvIdx <= 4);

        bulk = candList->toBulk();
        FCITX_ASSERT(bulk);
        seen.clear();
        for (int i = 0; i < bulk->totalSize(); i++) {
            FCITX_ASSERT(
                seen.insert(bulk->candidateFromAll(i).text().toString())
                    .second);
        }
        // All previously learned "ni*" predictions remain reachable.
        FCITX_ASSERT(seen.contains("肉"));
        FCITX_ASSERT(seen.contains("日本語"));
        FCITX_ASSERT(seen.contains("日本"));
        sendKey(testfrontend, uuid, Key(FcitxKey_Escape), /*release=*/false);

        // Explicit Tab (action_predict) still switches to pure prediction mode.
        sendText(testfrontend, uuid, "niho", /*release=*/false);
        sendKey(testfrontend, uuid, Key(FcitxKey_Tab), /*release=*/false);
        candList = ic->inputPanel().candidateList();
        FCITX_ASSERT(candList && !candList->empty());
        FCITX_ASSERT(candList->cursorIndex() == 0);
        std::string topPred = candList->candidate(0).text().toString();
        FCITX_ASSERT(ic->inputPanel().preedit().toString() == topPred);
        testfrontend->call<ITestFrontend::pushCommitExpectation>(topPred);
        candList->candidate(0).select(ic);
        FCITX_ASSERT(ic->inputPanel().preedit().toString().empty());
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
    testPreviewLiveCandidatesAndPendingN(&instance);
    testPreviewSingleSegmentCommit(&instance);
    testPreviewMultiSegmentFullSentence(&instance);
    testPreviewMultiSegmentStepSelection(&instance);
    testPreviewVirtualAndKeypadDigits(&instance);
    testPreviewPaging(&instance);
    testPreviewConvertToKatakanaAndNicola(&instance);
    testPreviewMergedWithPrediction(&instance);
    instance.eventDispatcher().schedule([&instance]() { instance.exit(); });
    instance.exec();

    return 0;
}
