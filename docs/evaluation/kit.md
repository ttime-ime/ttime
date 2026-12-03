# Evaluation kit

For a 20-minute session with a Tibetologist: what to give the participant, what the facilitator does, and where to record what happened.

> Copied from the retired web playground on 3 December 2026, wording unchanged. It still
> refers to the web prototype (Writing Room, inspector, Latin and Diplomatic tabs, symbol
> review page), which is no longer published. Adapt those parts to the installed apps
> before using it.

## Ground rules

- Two or more sessions if possible, one with an experienced Tibetologist.
- Observe tasks. Do not ask the participant to approve a feature list.
- Ask permission before keeping any sample text. Nothing is collected automatically.
- Separate what you saw from what you assume, and say what you would reject or defer.
- This is a web prototype, not the macOS input method. Do not judge the installed experience from it.

Before: open the Writing Room in the participant's usual browser, check Tibetan displays, and ask for two or three difficult sequences from their field. After, within a day: complete the log, update the ranked backlog, and write down what to reject or defer.

## Task sheet (for the participant)

Open the Writing Room. Type in EWTS; Tibetan appears. Highlighted text is still settling and becomes fixed when you press space or Enter. Think aloud if you can.

1. **Write a short phrase.** Type a line of Tibetan you would normally write, such as a title or a sentence from your work. Tell us when it looks right.
2. **Correct a mistake.** Change one syllable in the middle of the line. Then add one more word at the end.
3. **Sanskrit.** Enter a Sanskrit mantra or a Sanskrit term from your own field, written in Tibetan script.
4. **Marks.** Add a mark you often need that is not an ordinary letter: a head mark, a special shad, a bracket, a number, or something else. Use whatever route you like.
5. **Inspect and copy.** Choose a sequence you find difficult. Look at what the page shows about it below the editor. Copy it.

Afterwards, if you are willing, open the symbol review page, mark any label or EWTS that is wrong, and add anything missing. Nothing is sent anywhere unless you press a button.

## Session script (for the facilitator)

### Opening, before the clock

- Thank them. This tests the prototype, not the participant.
- “Nothing you type is sent anywhere. I will ask before I keep any text.”
- “If something is confusing, say so. That is the useful result.”
- Ask consent to take notes, and separately to keep any sample text.

### 0–4 min: current workflow

Ask, and let them talk: what keyboard or input method do you use for Tibetan, and why? What makes you leave the keyboard? Which marks, Sanskrit stacks, names or terms are hard to enter? How often do you convert between Tibetan Unicode and EWTS? Does it differ for classical, modern, or manuscript transcription?

Observe: tools named, workarounds, pain points. Do not suggest features.

### 4–9 min: ordinary Tibetan in the Writing Room

Give tasks 1 and 2. Say nothing about how it works. Afterwards ask: “Was anything surprising?” “Did you check the output? How?”

Observe: speed, hesitation, errors, how they handle the highlighted text, whether they trust the result, editing friction (backspace, moving the cursor).

### 9–14 min: Sanskrit and rare punctuation

Give tasks 3 and 4. Let them find the Symbols tab themselves; if they have not after about a minute, note that, then point to it. Ask: “What is missing?” “Is the label what you would call it?”

Observe: do they search, browse by category, or type EWTS? Which marks do they reach for? Which do they look for and not find?

### 14–17 min: inspect and copy a difficult sequence

Give task 5 and point them to the inspector under the editor. Ask: “Would you want to see this while writing, or only on request?”

Observe: whether code points and the NFC line mean anything to them, whether the diagnostics help, whether they would copy this into their own document.

### 17–20 min: toolbar or on-demand menu

Describe both (no prototype yet): a small always-visible toolbar of marks and stacks beside the text, or a menu that appears only when asked, for example with a shortcut. Ask which they prefer and why. Then one question each, noting the answers:

- Would completions help, or interrupt your work?
- Which corrections would be unacceptable in a diplomatic transcription?
- What would make you switch from your present method?

### Closing

Ask if they are willing to mark entries on the symbol review page later. Ask permission to keep any sample text, and say what for. Thank them, and say what happens next and when they will hear back.

## Functions to test

Candidates only. None is a commitment, and most are not built. Ask what the participant does today before showing any of them, and record how often they would use it. Each must earn its place by making Tibetan writing more accurate, more predictable or less laborious.

| Function | What to learn | Status |
|---|---|---|
| **Latin escape** | How often they switch between Tibetan and Latin, how they do it now, and whether a toggle, an inline syntax or the OS input switch suits them. Try the Latin tab: does the shortcut collide with anything of theirs, and is the state obvious? | First version in the web prototype (Latin tab, Alt+Shift+L); shortcut and switching rule open |
| **Diacritic dead keys in direct mode** (ā ī ū ṛ ṝ ḷ ḹ ṃ ḥ ṅ ñ ṭ ḍ ṇ ś ṣ) | Which layout or method they use for these letters today, and which trigger works across their keyboard layouts. Needed on macOS, Windows and Linux. | Built in the web prototype (Latin tab): `;` or `:` then a key; not yet on macOS, Windows or Linux |
| **See-through typing** | Whether seeing the typed EWTS, the syllable's parts and warnings beside the caret helps or distracts. | Not built; web prototype proposed |
| **Sanskrit from IAST** | Whether typing Sanskrit in IAST and getting Tibetan-script stacks matches a real task. | Idea |
| **Paste and diagnose** | How often they receive Tibetan text with problems, and what the problems are (order, stray marks, legacy fonts). | Partly in the Converter; idea for more |
| **Diplomatic mode** | Which automatic changes are unacceptable, whether the reported choices are the right ones, and what else must be reported. Switch it on in the Diplomatic tab of the Writing Room and try `kaa`, `oM`, `ghri`. | Built in the web prototype (reports only; text unchanged) |
| **Personal abbreviations** | Which phrases, names or formulas they type repeatedly. | Idea (roadmap P2) |
| **Symbols with recents and favourites** | Which marks they look up or copy, and how often. | Symbols panel built; recents not |
| **Stack composer** | Whether uncommon stacks are hard to type, to remember or to render. | Only if difficulty is observed |

Not planned: next-syllable prediction (a spike on classical prose saved too little to justify it) and automatic correction of scholarly text.

## Findings log

A template to copy into your own notes. Keep one section per session and update the ranked backlog afterwards.

```markdown
# Findings log

One copy of the session section per session. Keep the backlog at the end up to date.

## Session

- Date:
- Participant (initials or role only):
- Experience with Tibetan (classical, modern, manuscripts; years):
- Current input method:
- Browser and device:
- Consent to keep sample text (yes/no, what for):
- Facilitator:

### Observations (what happened)

| # | Time | Task | What was observed | Severity (blocker / friction / minor) | Workaround used |
|---|---|---|---|---|---|

### Said by the participant (quote or close paraphrase)

| # | Topic | Statement |
|---|---|---|

### Answers

- Completions help or interrupt:
- Unacceptable corrections in diplomatic transcription:
- Toolbar or on-demand menu, and why:
- What would make them switch:
- Marks or letters looked for and not found:
- Labels or EWTS they disagreed with:

### Assumptions (not observed; to test)

-

### Defects found

| # | What | Reproduce with | Issue link |
|---|---|---|---|

## Ranked backlog (across sessions)

Rank by how often it was observed and how much it hurt. Say how many sessions
support each line.

| Rank | Feature or fix | Observed in (sessions) | Severity | Evidence | Decision (build / defer / reject) |
|---|---|---|---|---|---|

### To reject or defer, and why

-

### Revised product hypothesis

-
```
