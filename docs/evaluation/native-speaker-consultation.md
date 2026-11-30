# Native-speaker consultation and usability plan

**Status:** Plan only, 30 November 2026. No one has been contacted. The existing
kit (`README.md` here, `playground/evaluate.html`) is for Tibetologists. This plan
adds a separate track for people who write Tibetan or Dzongkha as their own
language. Do not assume the two groups want the same things: the scholarly
requirements (Wylie, Sanskrit, diplomatic output) are a Western academic
convention, and the native-speaker requirements are **unknown**.

## 1. Questions (hypotheses, not facts)

1. Which keyboards do people actually use today, on which devices (phone, Windows,
   macOS, Linux), and why?
2. Do they switch between Tibetan and Latin, and how often? Which separator,
   shortcut or mode works for them?
3. Is Wylie something they type, tolerate or avoid?
4. How do Bhutanese users type Dzongkha in practice (the 2009 standard layout,
   Keyman, phone keyboards)?
5. What goes wrong: broken stacks, backspace behaviour, wrong tsheg/shad,
   missing fonts, mixed scripts?
6. Would word completion, spelling help or a dictionary change their writing?
   What would they never want automatic?
7. Which interface language do they want: Tibetan, Dzongkha, English, Chinese,
   Nepali, Hindi?
8. Would a visual stacker be used, by whom, for what?

## 2. Groups

| Group | Why | Recruiting route (to decide) |
|---|---|---|
| Tibetan-language writers: students, editors, translators | Daily typists | Community organisations, libraries, university programmes |
| Bhutanese Dzongkha users | Different standard and orthography | Contacts in Bhutan; institutions; do **not** assume a single source speaks for all |
| Learners | New to the script | Teachers |
| Library and archive staff | Cataloguing, long-term text | Institutions |
| Accessibility users | Screen readers, switch access | Targeted |

Aim for people in more than one country and more than one dialect group.
Recruitment is a task for the maintainer; this document makes no contact.

## 3. Methods

- Short semi-structured interviews, with an interpreter where needed.
- Observation of a typing task on the participant's own device and layout
  (what they do, not what they say).
- A typing task on T-Time with EWTS, then with a direct layout (when one
  exists), counting errors and recovery.
- A paper or screen card sort for interface wording.
- Think-aloud on the Stacker and Symbols.
- Follow-up survey in Tibetan, Dzongkha and English, translated by native
  speakers, not by us.

## 4. Ethics and practicalities

- Informed consent in the participant's language; no recording without it.
- No personal data in public issues. Store notes without names; keep a
  coding key apart.
- Payment or acknowledgement should be agreed in advance.
- Do not ask participants to test on sensitive documents.
- Findings are written up as observations with dates and numbers of
  participants, never as "native speakers want X".
- Respect political sensitivity around naming (Tibetan, Bhutanese,
  Dzongkha, the `dz`/`bt` code history in XKB).

## 5. Decisions the results should drive

- Whether to implement a direct layout at all (issue #15), and which first.
- Whether completion is wanted (reopens the 2026-11-02 no-go).
- Language profiles and orthography checks.
- Localisation languages and process.
- The default mode and Latin-escape rule for each audience.

## 6. Output

A dated findings log in this directory, one file per round, with: participants
(count and broad description only), tasks, observed problems, quotes with
consent, and the decisions affected. The ranked backlog is updated from it.
