/* -*- Mode: C; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 *  Copyright (C) 2004 - 2005 Hiroyuki Ikezoe <poincare@ikezoe.net>
 *  Copyright (C) 2004 - 2005 Takuro Ashie <ashie@homa.ne.jp>
 *  SPDX-FileCopyrightText: 2012 CSSlayer <wengxt@gmail.com>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

/*
 * The original code is scim_uim_imengine.cpp in scim-uim-0.1.3.
 * SPDX-FileCopyrightText: 2004 James Su <suzhe@tsinghua.org.cn>
 */

#include "state.h"
#include "action.h"
#include "config.h"
#include "conversion.h"
#include "engine.h"
#include "key2kana_table.h"
#include "preedit.h"
#include "utils.h"
#include <algorithm>
#include <clipboard_public.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fcitx-utils/capabilityflags.h>
#include <fcitx-utils/i18n.h>
#include <fcitx-utils/key.h>
#include <fcitx-utils/keysym.h>
#include <fcitx-utils/log.h>
#include <fcitx/candidatelist.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputpanel.h>
#include <fcitx/statusarea.h>
#include <fcitx/text.h>
#include <fcitx/userinterface.h>
#include <functional>
#include <memory>
#include <string>
#include <sys/types.h>
#include <unistd.h>
#include <utility>

AnthyState::AnthyState(fcitx::InputContext *ic, AnthyEngine *engine,
                       fcitx::Instance *instance)
    : ic_(ic), engine_(engine), instance_(instance), preedit_(*this),
      preeditVisible_(false), nConvKeyPressed_(0),
      prevInputMode_(InputMode::HIRAGANA), cursorPos_(0), uiUpdate_(false) {
    configure();
}

AnthyState::~AnthyState() {}

// FIXME!
bool AnthyState::isNicolaThumbShiftKey(const fcitx::KeyEvent &key) const {
    if (typingMethod() != TypingMethod::NICOLA) {
        return false;
    }

    if (util::match_key_event(*config().key->leftThumbKeys, key.rawKey(),
                              fcitx::KeyStates(0xFFFF)) ||
        util::match_key_event(*config().key->rightThumbKeys, key.rawKey(),
                              fcitx::KeyStates(0xFFFF))) {
        return true;
    }

    return false;
}

bool AnthyState::processKeyEventInput(const fcitx::KeyEvent &key) {
    if (!preedit_.canProcessKeyEvent(key)) {
        return false;
    }

    if (preedit_.isConverting()) {
        if (isRealtimeConversion()) {
            action_revert();
        } else if (!isNicolaThumbShiftKey(key)) {
            action_commit(*config().general->learnOnAutoCommit);
        }
    }

    bool need_commit = preedit_.processKeyEvent(key);

    if (need_commit) {
        if (isRealtimeConversion() && inputMode() != InputMode::LATIN &&
            inputMode() != InputMode::WIDE_LATIN) {
            preedit_.convert(FCITX_ANTHY_CANDIDATE_DEFAULT, isSingleSegment());
        }
        action_commit(*config().general->learnOnAutoCommit);
    } else {
        if (isRealtimeConversion()) {
            preedit_.convert(FCITX_ANTHY_CANDIDATE_DEFAULT, isSingleSegment());
            preedit_.selectSegment(-1);
        }
        // show_preedit_string ();
        preeditVisible_ = true;
        setPreedition();
    }

    return true;
}

bool AnthyState::processKeyEventLookupKeybind(const fcitx::KeyEvent &key) {

    if (key.isRelease()) {
        return false;
    }

    lastKey_ = key.rawKey();

    /* try to find a "insert a blank" action to be not stolen a blank key
     * when entering the pseudo ascii mode.
     */
    if (pseudoAsciiMode() != 0 &&
        *config().general->romajiPseudoAsciiBlankBehavior &&
        preedit_.isPseudoAsciiMode()) {
        auto it = std::ranges::find_if(actions_, [](const Action &action) {
            return action.name() == "INSERT_SPACE";
        });
        if (it != actions_.end() && it->perform(key)) {
            return true;
        }
    }

    for (auto &action : actions_) {
        if (action.perform(key)) {
            lastKey_ = fcitx::Key();
            return true;
        }
    }

    if (canSelectCandidateByDirectKey(key)) {
        int choose = key.rawKey().keyListIndex(util::selection_keys());
        if (choose >= 0) {
            auto candList = ic_->inputPanel().candidateList();
            if (candList && candList->size() > choose) {
                candList->candidate(choose).select(ic_);
                lastKey_ = fcitx::Key();
                return true;
            }
        }
    }

    lastKey_ = fcitx::Key();

    return false;
}

bool AnthyState::processKeyEventLatinMode(const fcitx::KeyEvent &key) {
    if (key.isRelease()) {
        return false;
    }

    if (util::key_is_keypad(key.rawKey())) {
        std::string wide;
        auto str = util::keypad_to_string(key);
        if (*config().general->tenKeyType == TenKeyType::WIDE) {
            wide = util::convert_to_wide(str);
        } else {
            wide = str;
        }
        if (!wide.empty()) {
            commitString(wide);
            return true;
        }
        return false;

    } // for Multi/Dead key
    return false;
}

bool AnthyState::processKeyEventWideLatinMode(const fcitx::KeyEvent &key) {
    if (key.isRelease()) {
        return false;
    }

    std::string wide;
    auto str = util::keypad_to_string(key);
    if (util::key_is_keypad(key.rawKey()) &&
        *config().general->tenKeyType == TenKeyType::HALF) {
        wide = str;
    } else {
        wide = util::convert_to_wide(str);
    }
    if (!wide.empty()) {
        commitString(wide);
        return true;
    }

    return false;
}

bool AnthyState::processKeyEvent(const fcitx::KeyEvent &key) {
    // FIXME!
    // for NICOLA thumb shift key
    if (typingMethod() == TypingMethod::NICOLA && isNicolaThumbShiftKey(key)) {
        if (processKeyEventInput(key)) {
            return true;
        }
    }

    // lookup user defined key bindings
    if (processKeyEventLookupKeybind(key)) {
        return true;
    }

    if (key.rawKey().isDigit() && canSelectCandidateByDirectKey(key)) {
        return false;
    }

    // for Latin mode
    if (preedit_.inputMode() == InputMode::LATIN) {
        return processKeyEventLatinMode(key);
    }

    // for wide Latin mode
    if (preedit_.inputMode() == InputMode::WIDE_LATIN) {
        return processKeyEventWideLatinMode(key);
    }

    // for other mode
    if (typingMethod() != TypingMethod::NICOLA || !isNicolaThumbShiftKey(key)) {
        if (processKeyEventInput(key)) {
            return true;
        }
    }

    return preedit_.isPreediting();
}

void AnthyState::movePreeditCaret(unsigned int pos) {
    preedit_.setCaretPosByChar(pos);
    setPreedition();
    // TODO
}

void AnthyState::selectCandidateNoDirect(unsigned int item) {
    if (preedit_.isPredicting() && !preedit_.isConverting()) {
        action_predict();
    }

    // update lookup table
    cursorPos_ = item;

    // update preedit
    preedit_.selectCandidate(cursorPos_);
    setPreedition();

    setLookupTable();

    // update aux string
    if (*config().general->showCandidatesLabel) {
        setAuxString();
    }
}

void AnthyState::selectCandidate(unsigned int item) {
    selectCandidateNoDirect(item);

    if (showCandidateOnInput() && preedit_.isConverting() &&
        preedit_.selectedSegment() + 1 >= preedit_.nrSegments()) {
        action_commit(*config().general->learnOnManualCommit);
        return;
    }

    unsetLookupTable();
    action_select_next_segment();
}

void AnthyState::reset() {
    ic_->inputPanel().reset();

    preedit_.clear();
    unsetLookupTable();

    preeditVisible_ = false;
    setPreedition();
}

bool AnthyState::supportClientPreedit() {
    return ic_->capabilityFlags().test(fcitx::CapabilityFlag::Preedit);
}

void AnthyState::setPreedition() {
    preedit_.updatePreedit();
    uiUpdate_ = true;
}

void AnthyState::updateUI() {
    if (uiUpdate_) {
        updateAutoCandidates();
        uiUpdate_ = false;
        ic_->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
        ic_->updatePreedit();
    }
}

void AnthyState::setAuxString() {
    if (!ic_->inputPanel().candidateList() ||
        ic_->inputPanel().candidateList()->empty()) {
        return;
    }

    if (auto *bulk = ic_->inputPanel().candidateList()->toBulk()) {
        char buf[256];
        sprintf(buf, _("(%d / %d)"), cursorPos_ + 1, bulk->totalSize());
        updateAuxString(buf);
    }
}

std::shared_ptr<fcitx::CandidateList> AnthyState::setLookupTable() {

    // if (!is_selecting_candidates ()) {
    if (isRealtimeConversion() && preedit_.selectedSegment() < 0) {
        // select latest segment
        int n = preedit_.nrSegments();
        if (n < 1) {
            return 0;
        }
        preedit_.selectSegment(n - 1);
    }

    // prepare candidates
    auto candList = preedit_.candidates();

    if (!candList || candList->empty()) {
        unsetLookupTable();
        return nullptr;
    }

    // update preedit
    preedit_.selectCandidate(cursorPos_);
    setPreedition();

    bool beyond_threshold =
        showCandidateOnInput() ||
        (int)nConvKeyPressed_ >= *config().general->nTriggersToShowCandWin;

    bool setCandidateList = preedit_.isPredicting() || beyond_threshold;

    if (cursorPos_ >= 0 && cursorPos_ < candList->size()) {
        candList->setGlobalCursorIndex(cursorPos_);
        candList->setPage(cursorPos_ / *config().general->pageSize);
    }
    uiUpdate_ = true;

    if (setCandidateList) {
        ic_->inputPanel().setCandidateList(std::move(candList));

        if (*config().general->showCandidatesLabel) {
            setAuxString();
        }
        return ic_->inputPanel().candidateList();
    }
    ic_->inputPanel().setCandidateList(nullptr);
    return std::shared_ptr<fcitx::CandidateList>(candList.release());
}

void AnthyState::unsetLookupTable() {
    ic_->inputPanel().setCandidateList(nullptr);
    nConvKeyPressed_ = 0;
    cursorPos_ = 0;

    ic_->inputPanel().setAuxUp(fcitx::Text());
}

bool AnthyState::showCandidateOnInput() const {
    return *config().general->nTriggersToShowCandWin == 0;
}

void AnthyState::updateAutoCandidates() {
    if (!preedit_.isPreediting()) {
        return;
    }

    if (showCandidateOnInput()) {
        if (preedit_.isConverting()) {
            if (!isSelectingCandidates() && !isRealtimeConversion() &&
                preedit_.selectedCandidate() >= 0) {
                resetCursor(preedit_.selectedCandidate());
                setLookupTable();
            }
        } else {
            preedit_.previewConvert(isSingleSegment());
            auto candList = preedit_.candidates();
            if (candList && !candList->empty()) {
                ic_->inputPanel().setCandidateList(std::move(candList));
            } else {
                ic_->inputPanel().setCandidateList(nullptr);
            }
        }
        return;
    }

    updatePrediction();
}

void AnthyState::updatePrediction() {
    if (!*config().general->predictOnInput || !preedit_.isPreediting() ||
        preedit_.isConverting()) {
        return;
    }

    preedit_.predict();
    auto candList = preedit_.candidates();
    if (candList && !candList->empty()) {
        ic_->inputPanel().setCandidateList(std::move(candList));
    } else {
        ic_->inputPanel().setCandidateList(nullptr);
    }
}

void AnthyState::syncPeriodCommaStyle() {
    engine_->periodStyleAction()->update(ic_);

    switch (engine_->periodCommaStyle()) {
    case PeriodCommaStyle::WIDELATIN:
        preedit_.setCommaStyle(CommaStyle::WIDE);
        preedit_.setPeriodStyle(PeriodStyle::WIDE);
        break;
    case PeriodCommaStyle::LATIN:
        preedit_.setCommaStyle(CommaStyle::HALF);
        preedit_.setPeriodStyle(PeriodStyle::HALF);
        break;
    case PeriodCommaStyle::WIDELATIN_JAPANESE:
        preedit_.setCommaStyle(CommaStyle::WIDE);
        preedit_.setPeriodStyle(PeriodStyle::JAPANESE);
        break;
    case PeriodCommaStyle::JAPANESE:
    default:
        preedit_.setCommaStyle(CommaStyle::JAPANESE);
        preedit_.setPeriodStyle(PeriodStyle::JAPANESE);
        break;
    }
}

void AnthyState::syncSymbolStyle() {
    engine_->symbolStyleAction()->update(ic_);
    switch (engine_->symbolStyle()) {
    case SymbolStyle::WIDEBRACKET_WIDESLASH:
        preedit_.setBracketStyle(BracketStyle::JAPANESE);
        preedit_.setSlashStyle(SlashStyle::WIDE);
        break;
    case SymbolStyle::CORNERBRACKET_WIDESLASH:
        preedit_.setBracketStyle(BracketStyle::WIDE);
        preedit_.setSlashStyle(SlashStyle::WIDE);
        break;
    case SymbolStyle::CORNERBRACKET_MIDDLEDOT:
        preedit_.setBracketStyle(BracketStyle::WIDE);
        preedit_.setSlashStyle(SlashStyle::JAPANESE);
        break;
    case SymbolStyle::JAPANESE:
    default:
        preedit_.setBracketStyle(BracketStyle::JAPANESE);
        preedit_.setSlashStyle(SlashStyle::JAPANESE);
        break;
    }
}

void AnthyState::setInputMode(InputMode mode, bool propagate) {
    if (mode != inputMode()) {
        preedit_.setInputMode(mode);
        setPreedition();
    }

    engine_->inputModeAction()->update(ic_);
    if (!engine_->constructed()) {
        return;
    }
    if (ic_->hasFocus() && instance_->inputMethod(ic_) == "anthy") {
        instance_->showInputMethodInformation(ic_);
    }
    if (propagate && engine_->propertyFactory().registered()) {
        ic_->updateProperty(&engine_->propertyFactory());
    }
}

void AnthyState::syncConversionMode() {
    engine_->conversionModeAction()->update(ic_);
}

void AnthyState::syncTypingMethod() {
    preedit_.setTypingMethod(engine_->typingMethod());
    preedit_.setPseudoAsciiMode(pseudoAsciiMode());

    engine_->typingMethodAction()->update(ic_);
}

bool AnthyState::isSelectingCandidates() {
    return ic_->inputPanel().candidateList() &&
           !ic_->inputPanel().candidateList()->empty();
}

bool AnthyState::canSelectCandidateByDirectKey(const fcitx::KeyEvent &key) {
    if (key.isVirtual() || util::key_is_keypad(key.rawKey()) ||
        !isSelectingCandidates()) {
        return false;
    }
    return !(preedit_.isPredicting() && !preedit_.isConverting() &&
             !*config().general->useDirectKeyOnPredict);
}

void AnthyState::deactivate() {}

bool AnthyState::action_convert() {
    if (!preedit_.isPreediting()) {
        return false;
    }

    if (!preedit_.isConverting()) {
        // show conversion string
        preedit_.finish();
        preedit_.convert(FCITX_ANTHY_CANDIDATE_DEFAULT, isSingleSegment());
        setPreedition();
        nConvKeyPressed_++;
        setLookupTable();
        return true;
    }

    return false;
}

bool AnthyState::action_predict() {
    if (!preedit_.isPreediting()) {
        return false;
    }

    if (preedit_.isConverting()) {
        return false;
    }

    if (!preedit_.isPredicting()) {
        preedit_.predict();
    }

    preedit_.selectCandidate(0);
    setPreedition();
    nConvKeyPressed_++;
    setLookupTable();
    selectCandidateNoDirect(0);

    return true;
}

bool AnthyState::action_revert() {
    if (preedit_.isReconverting()) {
        preedit_.revert();
        commitString(preedit_.string());
        reset();
        return true;
    }

    if (!preedit_.isPreediting()) {
        return false;
    }

    if (!preedit_.isConverting()) {
        reset();
        return true;
    }

    unsetLookupTable();
    preedit_.revert();
    setPreedition();

    return true;
}

bool AnthyState::action_cancel_all() {
    if (!preedit_.isPreediting()) {
        return false;
    }

    reset();
    return true;
}

bool AnthyState::action_commit(bool learn, bool do_real_commit) {
    if (!preedit_.isPreediting()) {
        return false;
    }

    if (preedit_.isConverting()) {
        if (do_real_commit) {
            commitString(preedit_.string());
        }
        if (learn) {
            preedit_.commit();
        }
    } else {
        preedit_.finish();
        if (do_real_commit) {
            commitString(preedit_.string());
        }
    }

    reset();

    return true;
}

bool AnthyState::action_commit_follow_preference() {
    return action_commit(*config().general->learnOnManualCommit);
}

bool AnthyState::action_commit_reverse_preference() {
    return action_commit(!*config().general->learnOnManualCommit);
}

bool AnthyState::action_back() {
    if (!preedit_.isPreediting()) {
        return false;
    }

    if (preedit_.isConverting()) {
        action_revert();
        if (!isRealtimeConversion()) {
            return true;
        }
    }

    preedit_.erase();

    if (preedit_.length() > 0) {
        if (isRealtimeConversion()) {
            preedit_.convert(FCITX_ANTHY_CANDIDATE_DEFAULT, isSingleSegment());
            preedit_.selectSegment(-1);
        }
        setPreedition();
    } else {
        reset();
    }

    return true;
}

bool AnthyState::action_delete() {
    if (!preedit_.isPreediting()) {
        return false;
    }

    if (preedit_.isConverting()) {
        action_revert();
        if (!isRealtimeConversion()) {
            return true;
        }
    }

    preedit_.erase(false);

    if (preedit_.length() > 0) {
        if (isRealtimeConversion()) {
            preedit_.convert(FCITX_ANTHY_CANDIDATE_DEFAULT, isSingleSegment());
            preedit_.selectSegment(-1);
        }
        setPreedition();
    } else {
        reset();
    }

    return true;
}

bool AnthyState::action_insert_space() {
    std::string str;
    bool is_wide = false;
    bool retval = false;

    if (preedit_.isPreediting() &&
        !*config().general->romajiPseudoAsciiBlankBehavior) {
        return false;
    }
    // Determine whether to insert a wide space or half space based on
    // configuration.
    switch (*config().general->spaceType) {
    case SpaceType::FOLLOWMODE: {
        const InputMode mode = inputMode();
        // Insert wide space unless in LATIN, HALF_KATAKANA, or pseudo ASCII
        // mode.
        is_wide =
            (mode != InputMode::LATIN && mode != InputMode::HALF_KATAKANA &&
             !preedit_.isPseudoAsciiMode());
        break;
    }
    case SpaceType::WIDE:
        is_wide = true;
        break;
    case SpaceType::HALF:
        is_wide = false;
        break;
    }

    if (is_wide) {
        str = "\xE3\x80\x80";
        retval = true;
    } else if (typingMethod() == TypingMethod::NICOLA || // FIXME! it's a ad-hoc
                                                         // solution.
               preedit_.isPseudoAsciiMode() ||
               (lastKey_.sym() != FcitxKey_space &&
                lastKey_.sym() != FcitxKey_KP_Space)) {
        str = " ";
        retval = true;
    }

    if (retval) {
        if (preedit_.isPseudoAsciiMode()) {
            preedit_.append(lastKey_, str);
            // show_preedit_string ();
            preeditVisible_ = true;
            setPreedition();
        } else {
            commitString(str);
        }
    }

    return retval;
}

bool AnthyState::action_insert_alternative_space() {
    bool is_wide = false;

    if (preedit_.isPreediting()) {
        return false;
    }

    if (*config().general->spaceType == SpaceType::FOLLOWMODE) {
        const InputMode mode = inputMode();
        is_wide =
            (mode == InputMode::LATIN || mode == InputMode::HALF_KATAKANA);
    } else if (*config().general->spaceType != SpaceType::WIDE) {
        is_wide = true;
    }

    if (is_wide) {
        commitString("\xE3\x80\x80");
        return true;
    }
    if (typingMethod() == TypingMethod::NICOLA || // FIXME! it's a ad-hoc
                                                  // solution.
        (lastKey_.sym() != FcitxKey_space &&
         lastKey_.sym() != FcitxKey_KP_Space)) {
        commitString(" ");
        return true;
    }

    return false;
}

bool AnthyState::action_insert_half_space() {
    if (preedit_.isPreediting()) {
        return false;
    }

    if (lastKey_.sym() != FcitxKey_space &&
        lastKey_.sym() != FcitxKey_KP_Space) {
        commitString(" ");
        return true;
    }

    return false;
}

bool AnthyState::action_insert_wide_space() {
    if (preedit_.isPreediting()) {
        return false;
    }

    commitString("\xE3\x80\x80");

    return true;
}

bool AnthyState::action_move_caret_backward() {
    if (!preedit_.isPreediting()) {
        return false;
    }
    if (preedit_.isConverting()) {
        return false;
    }

    preedit_.moveCaret(-1);
    setPreedition();

    return true;
}

bool AnthyState::action_move_caret_forward() {
    if (!preedit_.isPreediting()) {
        return false;
    }
    if (preedit_.isConverting()) {
        return false;
    }

    preedit_.moveCaret(1);
    setPreedition();

    return true;
}

bool AnthyState::action_move_caret_first() {
    if (!preedit_.isPreediting()) {
        return false;
    }
    if (preedit_.isConverting()) {
        return false;
    }

    preedit_.setCaretPosByChar(0);
    setPreedition();

    return true;
}

bool AnthyState::action_move_caret_last() {
    if (!preedit_.isPreediting()) {
        return false;
    }
    if (preedit_.isConverting()) {
        return false;
    }

    preedit_.setCaretPosByChar(preedit_.utf8Length());
    setPreedition();

    return true;
}

bool AnthyState::action_select_prev_segment() {
    if (!preedit_.isConverting()) {
        return false;
    }

    unsetLookupTable();

    int idx = preedit_.selectedSegment();
    if (idx - 1 < 0) {
        int n = preedit_.nrSegments();
        if (n <= 0) {
            return false;
        }
        preedit_.selectSegment(n - 1);
    } else {
        preedit_.selectSegment(idx - 1);
    }
    setPreedition();

    return true;
}

bool AnthyState::action_select_next_segment() {
    if (!preedit_.isConverting()) {
        return false;
    }

    unsetLookupTable();

    int idx = preedit_.selectedSegment();
    if (idx < 0) {
        preedit_.selectSegment(0);
    } else {
        int n = preedit_.nrSegments();
        if (n <= 0) {
            return false;
        }
        if (idx + 1 >= n) {
            preedit_.selectSegment(0);
        } else {
            preedit_.selectSegment(idx + 1);
        }
    }
    setPreedition();

    return true;
}

bool AnthyState::action_select_first_segment() {
    if (!preedit_.isConverting()) {
        return false;
    }

    unsetLookupTable();

    preedit_.selectSegment(0);
    setPreedition();

    return true;
}

bool AnthyState::action_select_last_segment() {
    if (!preedit_.isConverting()) {
        return false;
    }

    int n = preedit_.nrSegments();
    if (n <= 0) {
        return false;
    }

    unsetLookupTable();

    preedit_.selectSegment(n - 1);
    setPreedition();

    return true;
}

bool AnthyState::action_shrink_segment() {
    if (!preedit_.isConverting()) {
        return false;
    }

    unsetLookupTable();

    preedit_.resizeSegment(-1);
    setPreedition();

    return true;
}

bool AnthyState::action_expand_segment() {
    if (!preedit_.isConverting()) {
        return false;
    }

    unsetLookupTable();

    preedit_.resizeSegment(1);
    setPreedition();

    return true;
}

bool AnthyState::action_commit_first_segment() {
    if (!preedit_.isConverting()) {
        if (preedit_.isPreediting()) {
            return action_commit(*config().general->learnOnManualCommit);
        }
        return false;
    }

    unsetLookupTable();

    commitString(preedit_.segmentString(0));
    if (*config().general->learnOnManualCommit) {
        preedit_.commit(0);
    } else {
        preedit_.clear(0);
    }

    setPreedition();

    return true;
}

bool AnthyState::action_commit_selected_segment() {
    if (!preedit_.isConverting()) {
        if (preedit_.isPreediting()) {
            return action_commit(*config().general->learnOnManualCommit);
        }
        return false;
    }

    unsetLookupTable();

    for (int i = 0; i <= preedit_.selectedSegment(); i++) {
        commitString(preedit_.segmentString(i));
    }
    if (*config().general->learnOnManualCommit) {
        preedit_.commit(preedit_.selectedSegment());
    } else {
        preedit_.clear(preedit_.selectedSegment());
    }

    setPreedition();

    return true;
}

bool AnthyState::action_commit_first_segment_reverse_preference() {
    if (!preedit_.isConverting()) {
        if (preedit_.isPreediting()) {
            return action_commit(!*config().general->learnOnManualCommit);
        }
        return false;
    }

    unsetLookupTable();

    commitString(preedit_.segmentString(0));
    if (!*config().general->learnOnManualCommit) {
        preedit_.commit(0);
    } else {
        preedit_.clear(0);
    }

    setPreedition();

    return true;
}

bool AnthyState::action_commit_selected_segment_reverse_preference() {
    if (!preedit_.isConverting()) {
        if (preedit_.isPreediting()) {
            return action_commit(!*config().general->learnOnManualCommit);
        }
        return false;
    }

    unsetLookupTable();

    for (int i = 0; i <= preedit_.selectedSegment(); i++) {
        commitString(preedit_.segmentString(i));
    }
    if (!*config().general->learnOnManualCommit) {
        preedit_.commit(preedit_.selectedSegment());
    } else {
        preedit_.clear(preedit_.selectedSegment());
    }

    setPreedition();

    return true;
}

bool AnthyState::action_select_next_candidate() {
    if (!preedit_.isConverting()) {
        return false;
    }

    // if (!is_selecting_candidates ())
    auto candList = setLookupTable();
    nConvKeyPressed_++;
    if (candList) {
        candList->toCursorMovable()->nextCandidate();
    }
    return true;
}

bool AnthyState::action_select_prev_candidate() {
    if (!preedit_.isConverting()) {
        return false;
    }
    // if (!is_selecting_candidates ())
    auto candList = setLookupTable();
    nConvKeyPressed_++;
    if (candList) {
        candList->toCursorMovable()->prevCandidate();
    }

    return true;
}

bool AnthyState::action_select_first_candidate() {
    if (!preedit_.isConverting()) {
        return false;
    }
    if (!isSelectingCandidates()) {
        return false;
    }

    cursorPos_ = 0;
    nConvKeyPressed_++;
    selectCandidateNoDirect(cursorPos_);
    return true;
}

bool AnthyState::action_select_last_candidate() {
    if (!preedit_.isConverting()) {
        return false;
    }
    if (!isSelectingCandidates()) {
        return false;
    }

    int end = ic_->inputPanel().candidateList()->toBulk()->totalSize() - 1;
    end = std::max(end, 0);
    cursorPos_ = end;
    nConvKeyPressed_++;
    selectCandidateNoDirect(cursorPos_);
    return true;
}

bool AnthyState::action_candidates_page_up() {
    if (!preedit_.isConverting() && !preedit_.isPreviewing()) {
        return false;
    }
    if (!isSelectingCandidates()) {
        return false;
    }

    if (auto *pageable = ic_->inputPanel().candidateList()->toPageable();
        pageable && pageable->hasPrev()) {
        pageable->prev();
        if (preedit_.isPreviewing()) {
            ic_->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
        }
    }

    return true;
}

bool AnthyState::action_candidates_page_down() {
    if (!preedit_.isConverting() && !preedit_.isPreviewing()) {
        return false;
    }
    if (!isSelectingCandidates()) {
        return false;
    }

    if (auto *pageable = ic_->inputPanel().candidateList()->toPageable();
        pageable && pageable->hasNext()) {
        pageable->next();
        if (preedit_.isPreviewing()) {
            ic_->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
        }
    }

    return true;
}

bool AnthyState::actionSelectCandidate(unsigned int i) {
    if (preedit_.isPreviewing() && !preedit_.isConverting()) {
        preedit_.finish();
        preedit_.convert(FCITX_ANTHY_CANDIDATE_DEFAULT, isSingleSegment());
        selectCandidate(i);
        return true;
    }
    if (preedit_.isPredicting() && !preedit_.isConverting()) {
        ic_->inputPanel().setCandidateList(preedit_.candidates());
        selectCandidate(i);
        return true;
    }
    if (preedit_.isConverting() && isSelectingCandidates()) {
        selectCandidate(i);
        return true;
    }

    return false;
}

bool AnthyState::actionCommitPreviewFullSentence() {
    if (!preedit_.isPreviewing() || preedit_.isConverting()) {
        return false;
    }

    preedit_.finish();
    preedit_.convert(FCITX_ANTHY_CANDIDATE_DEFAULT, isSingleSegment());
    return action_commit(*config().general->learnOnManualCommit);
}

bool AnthyState::actionCommitPreviewPrediction(int idx) {
    if (!preedit_.isPreviewing() || preedit_.isConverting()) {
        return false;
    }

    std::string str = preedit_.predictionString(idx);
    if (str.empty()) {
        return false;
    }

    commitString(str);
    if (*config().general->learnOnManualCommit) {
        preedit_.commitPrediction(idx);
    }
    reset();
    return true;
}

template <typename T>
T cycle_enum(T v, T size) {
    return static_cast<T>((static_cast<int>(v) + 1) % static_cast<int>(size));
}

bool AnthyState::action_circle_input_mode() {
    InputMode mode = inputMode();

    mode = cycle_enum(mode, InputMode::LAST);

    setInputMode(mode, /*propagate=*/true);
    saveConfig();

    return true;
}

bool AnthyState::action_circle_typing_method() {
    TypingMethod method;

    method = typingMethod();
    method = cycle_enum(method, TypingMethod::NICOLA);

    engine_->setTypingMethod(method);

    return true;
}

bool AnthyState::action_circle_kana_mode() {
    InputMode mode;

    if (inputMode() == InputMode::LATIN ||
        inputMode() == InputMode::WIDE_LATIN) {
        mode = InputMode::HIRAGANA;
    } else {
        switch (inputMode()) {
        case InputMode::HIRAGANA:
            mode = InputMode::KATAKANA;
            break;
        case InputMode::KATAKANA:
            mode = InputMode::HALF_KATAKANA;
            break;
        case InputMode::HALF_KATAKANA:
        default:
            mode = InputMode::HIRAGANA;
            break;
        }
    }

    setInputMode(mode, /*propagate=*/true);

    return true;
}

bool AnthyState::action_circle_latin_hiragana_mode() {
    InputMode mode = inputMode();

    if (mode == InputMode::LATIN) {
        mode = InputMode::HIRAGANA;
    } else if (mode == InputMode::HIRAGANA) {
        mode = InputMode::LATIN;
    }

    setInputMode(mode, /*propagate=*/true);

    return true;
}

bool AnthyState::action_latin_mode() {
    setInputMode(InputMode::LATIN, /*propagate=*/true);
    return true;
}

bool AnthyState::action_wide_latin_mode() {
    setInputMode(InputMode::WIDE_LATIN, /*propagate=*/true);
    return true;
}

bool AnthyState::action_hiragana_mode() {
    setInputMode(InputMode::HIRAGANA, /*propagate=*/true);
    return true;
}

bool AnthyState::action_katakana_mode() {
    setInputMode(InputMode::KATAKANA, /*propagate=*/true);
    return true;
}

bool AnthyState::action_half_katakana_mode() {
    setInputMode(InputMode::HALF_KATAKANA, /*propagate=*/true);
    return true;
}

bool AnthyState::action_cancel_pseudo_ascii_mode() {
    if (!preedit_.isPreediting()) {
        return false;
    }
    if (!preedit_.isPseudoAsciiMode()) {
        return false;
    }

    preedit_.resetPseudoAsciiMode();

    return true;
}

bool AnthyState::convertKana(CandidateType type) {
    if (!preedit_.isPreediting()) {
        return false;
    }

    if (preedit_.isReconverting()) {
        return false;
    }

    unsetLookupTable();

    if (preedit_.isConverting()) {
        int idx = preedit_.selectedSegment();
        if (idx < 0) {
            action_revert();
            preedit_.finish();
            preedit_.convert(type, true);
        } else {
            preedit_.selectCandidate(type);
        }
    } else {
        preedit_.finish();
        preedit_.convert(type, true);
    }

    setPreedition();

    return true;
}

bool AnthyState::action_convert_to_hiragana() {
    return convertKana(FCITX_ANTHY_CANDIDATE_HIRAGANA);
}

bool AnthyState::action_convert_to_katakana() {
    return convertKana(FCITX_ANTHY_CANDIDATE_KATAKANA);
}

bool AnthyState::action_convert_to_half() {
    return convertKana(FCITX_ANTHY_CANDIDATE_HALF);
}

bool AnthyState::action_convert_to_half_katakana() {
    return convertKana(FCITX_ANTHY_CANDIDATE_HALF_KATAKANA);
}

bool AnthyState::action_convert_to_latin() {
    return convertKana(FCITX_ANTHY_CANDIDATE_LATIN);
}

bool AnthyState::action_convert_to_wide_latin() {
    return convertKana(FCITX_ANTHY_CANDIDATE_WIDE_LATIN);
}

bool AnthyState::action_convert_char_type_forward() {
    if (!preedit_.isPreediting()) {
        return false;
    }

    unsetLookupTable();

    if (preedit_.isConverting()) {
        int idx = preedit_.selectedSegment();
        if (idx < 0) {
            action_revert();
            preedit_.finish();
            preedit_.convert(FCITX_ANTHY_CANDIDATE_HIRAGANA, true);
        } else {
            int cand = preedit_.selectedCandidate();
            switch (cand) {
            case FCITX_ANTHY_CANDIDATE_HIRAGANA:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_KATAKANA);
                break;
            case FCITX_ANTHY_CANDIDATE_KATAKANA:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_HALF_KATAKANA);
                break;
            case FCITX_ANTHY_CANDIDATE_HALF_KATAKANA:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_WIDE_LATIN);
                break;
            case FCITX_ANTHY_CANDIDATE_WIDE_LATIN:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_LATIN);
                break;
            case FCITX_ANTHY_CANDIDATE_LATIN:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_HIRAGANA);
                break;
            default:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_HIRAGANA);
                break;
            }
        }
    } else {
        preedit_.finish();
        preedit_.convert(FCITX_ANTHY_CANDIDATE_HIRAGANA, true);
    }

    setPreedition();

    return true;
}

bool AnthyState::action_convert_char_type_backward() {
    if (!preedit_.isPreediting()) {
        return false;
    }

    unsetLookupTable();

    if (preedit_.isConverting()) {
        int idx = preedit_.selectedSegment();
        if (idx < 0) {
            action_revert();
            preedit_.finish();
            preedit_.convert(FCITX_ANTHY_CANDIDATE_HIRAGANA, true);
        } else {
            int cand = preedit_.selectedCandidate();
            switch (cand) {
            case FCITX_ANTHY_CANDIDATE_HIRAGANA:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_LATIN);
                break;
            case FCITX_ANTHY_CANDIDATE_KATAKANA:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_HIRAGANA);
                break;
            case FCITX_ANTHY_CANDIDATE_HALF_KATAKANA:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_KATAKANA);
                break;
            case FCITX_ANTHY_CANDIDATE_WIDE_LATIN:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_HALF_KATAKANA);
                break;
            case FCITX_ANTHY_CANDIDATE_LATIN:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_WIDE_LATIN);
                break;
            default:
                preedit_.selectCandidate(FCITX_ANTHY_CANDIDATE_HIRAGANA);
                break;
            }
        }
    } else {
        preedit_.finish();
        preedit_.convert(FCITX_ANTHY_CANDIDATE_HIRAGANA, true);
    }

    setPreedition();

    return true;
}

bool AnthyState::action_reconvert() {
    if (preedit_.isPreediting()) {
        return false;
    }

    if (!ic_->capabilityFlags().test(fcitx::CapabilityFlag::SurroundingText)) {
        return true;
    }
    if (!ic_->surroundingText().isValid()) {
        return true;
    }

    const std::string surrounding_text(ic_->surroundingText().text());
    uint cursor_pos = ic_->surroundingText().cursor();
    uint anchor_pos = ic_->surroundingText().anchor();
    int32_t relative_selected_length = 0;

    if (cursor_pos == anchor_pos) {
        if (engine_->clipboard()) {
            auto primary_text =
                engine_->clipboard()->call<fcitx::IClipboard::primary>(ic_);
            uint new_anchor_pos = 0;
            if (util::surrounding_get_anchor_pos_from_selection(
                    surrounding_text, primary_text, cursor_pos,
                    &new_anchor_pos)) {
                anchor_pos = new_anchor_pos;
            } else {
                return true;
            }
        } else {
            // There is no selection text.
            return true;
        }
    }

    if (!util::surrounding_get_safe_delta(cursor_pos, anchor_pos,
                                          &relative_selected_length)) {
        return true;
    }

    const uint32_t selection_start = std::min(cursor_pos, anchor_pos);
    const uint32_t selection_length = abs(relative_selected_length);
    std::string text = util::utf8_string_substr(
        surrounding_text, selection_start, selection_length);

    ic_->surroundingText().deleteText(
        cursor_pos > anchor_pos ? -relative_selected_length : 0,
        selection_length);

    preedit_.convert(text);
    setPreedition();
    setLookupTable();

    return true;
}

bool AnthyState::action_add_word() const {
    util::launch_program(*config().command->addWordCommand);

    return true;
}

bool AnthyState::action_launch_dict_admin_tool() const {
    util::launch_program(*config().command->dictAdminCommand);

    return true;
}

TypingMethod AnthyState::typingMethod() const {
    return preedit_.typingMethod();
}

InputMode AnthyState::inputMode() const { return preedit_.inputMode(); }

bool AnthyState::isSingleSegment() {
    return (engine_->conversionMode() == ConversionMode::SINGLE_SEGMENT ||
            engine_->conversionMode() ==
                ConversionMode::SINGLE_SEGMENT_IMMEDIATE);
}

bool AnthyState::isRealtimeConversion() {
    return (
        engine_->conversionMode() == ConversionMode::MULTI_SEGMENT_IMMEDIATE ||
        engine_->conversionMode() == ConversionMode::SINGLE_SEGMENT_IMMEDIATE);
}

int AnthyState::pseudoAsciiMode() const {
    int retval = 0;
    TypingMethod m = typingMethod();

    if (m == TypingMethod::ROMAJI) {
        if (*config().general->romajiPseudoAsciiMode) {
            retval |= FCITX_ANTHY_PSEUDO_ASCII_TRIGGERED_CAPITALIZED;
        }
    }

    return retval;
}

void AnthyState::commitString(const std::string &str) {
    ic_->commitString(str);
}

#define APPEND_ACTION(key, func)                                               \
    {                                                                          \
        const fcitx::KeyList *hk;                                              \
        std::string name = #key;                                               \
        if (loaded) {                                                          \
            std::string str = (ACTION_CONFIG_##key##_KEY);                     \
            std::string keystr;                                                \
            style.getString(keystr, "KeyBindings", str);                       \
            key_profile().hk_##key = fcitx::Key::keyListFromString(keystr);    \
            hk = &key_profile().hk_##key;                                      \
        } else                                                                 \
            hk = &*config().m_key->hk_##key;                                   \
        PMF f;                                                                 \
        f = &AnthyState::func;                                                 \
        actions_[name] = Action(name, *hk, f);                                 \
    }

void AnthyState::copyTo(fcitx::InputContextProperty *property) {
    auto *other = static_cast<AnthyState *>(property);
    other->setInputMode(inputMode());
}

void AnthyState::configure() {
    auto *keyProfile = engine_->keyProfile();

    // clear old actions
    actions_.clear();
#define FOREACH_ACTION(KEY, func)                                              \
    {                                                                          \
        std::string name = #KEY;                                               \
        const fcitx::KeyList *hk;                                              \
        if (keyProfile) {                                                      \
            hk = &keyProfile->hk_##KEY;                                        \
        } else                                                                 \
            hk = &*config().key->hk_##KEY;                                     \
        actions_.emplace_back(name, *hk,                                       \
                              std::bind_front(&AnthyState::func, this));       \
    }
#include "action_defs.h"
#undef FOREACH_ACTION

    // set romaji settings
    preedit_.setSymbolHalf(*config().general->romajiHalfSymbol);
    preedit_.setNumberHalf(*config().general->romajiHalfNumber);

    // set input mode
    setInputMode(*config().general->inputMode);
    syncConversionMode();
    syncTypingMethod();
    syncPeriodCommaStyle();
    syncSymbolStyle();
}

void AnthyState::updateAuxString(const std::string &str) {
    fcitx::Text aux;
    aux.append(str);
    ic_->inputPanel().setAuxUp(aux);
    uiUpdate_ = true;
}

void AnthyState::resetCursor(int cursor) {
    if (cursor >= 0) {
        cursorPos_ = cursor;
    } else {
        cursor = 0;
    }
}

void AnthyState::autoCommit(fcitx::InputContextEvent &event) {
    if (event.type() == fcitx::EventType::InputContextFocusOut) {
        action_commit(*config().general->learnOnAutoCommit, false);
    } else if (event.type() ==
               fcitx::EventType::InputContextSwitchInputMethod) {
        action_commit(*config().general->learnOnAutoCommit);
    }
    reset();
}

/*
vi:ts=4:nowrap:ai:expandtab
*/
