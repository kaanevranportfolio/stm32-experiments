---
name: ticket
description: Start working a ticket when the user writes a ticket number or file name ("ticket 45", "/ticket 45", "T-45", "45 numaralı bilet", "T-045.md"), or a bare "ticket". The ticket is the instruction; do not ask what to do with it.
argument-hint: "[ticket number; empty picks the next ticket]"
---

# /ticket: work a ticket

Input: the number or name the user wrote (may be empty). The protocol is in CLAUDE.md / GEMINI.md; this file only adds how to pick, how to stop and how to finish. Ticket files are in English; talk to the user in the language they write in.

## 1. Pick

**With a number:** 45, 045, T-45, T-045, T-045.md, "bilet 45" all mean `tickets/T-045.md`. If it is not there, look in `tickets/` for a file that contains the number. If there is still none, say so in one sentence, list INDEX.md, stop.

**Without a number** (or from /go), do not ask which one. Read the Status lines of `tickets/T-*.md` and take the first match:
1. PAUSED with a Decision written: the most recently changed.
2. OPEN with every dependency DONE: the lowest number.
3. BLOCKED whose dependencies are now DONE.
4. IN_PROGRESS: it may have been interrupted; ask in one sentence before taking it over.

If tickets of the same rank cannot be told apart, list their numbers and ask. If nothing matches: "No ticket waiting", or "T-NNN needs a decision; say check to the coordinator".

## 2. Work

- Read INDEX.md and the ticket. Other files only if Input names them.
- Request (plus Decision, if any) is the whole job. If Decision says to close with the current result, fill Result, set DONE, do nothing else.
- OPEN or BLOCKED: check dependencies, then start; if one is not DONE, do not start and say which. PAUSED: with a Decision, continue from Remaining; without one, do not start and show Decision needed. DONE: leave it and say so.
- Starting: set Status IN_PROGRESS and update INDEX.md.
- Small ambiguity: make a reasonable assumption, record it under Assumptions, continue. A conflict with a project rule is not a small ambiguity: do not bend the rule, pause.
- If the project has a `verify.py` under `toolbox`: the gate line is the simulation result; do not open log, raw or result files. If the gate says STOP, do not retry; leave the ticket PAUSED and write the gate line under "Why stopped".

## 3. Stopping: disk first, chat second

1. Set Status PAUSED and update INDEX.md.
2. Fill If paused: Why stopped (the error text or the question itself), Remaining (concrete steps), Decision needed (options A/B with your recommendation).
3. Then at most 3 lines in chat: ticket number, status, "details are in the ticket; say check to the coordinator".

Never ask the user to copy an error or a status.

## 4. Finishing

**Verification** (only if the project has a `verify.py` under `toolbox`; otherwise skip this part). The level comes from the ticket's `Verify:` or `Doğrula:` line; without one, V1.
- V0 (text, figures, renames): the verifier is not called.
- V1 (new numbers) and V2 (last ticket before a freeze): before writing DONE, follow the verification steps in GEMINI.md: `verify.py pack`, call the `verifier` agent once with only the pack path, save its answer unchanged with `verify.py record`, answer every finding in Result with a `- D1: ...` line. Do not write DONE until `verify.py status` says OK.
- Give the verifier no summary, hint or reasoning of your own. Do not confirm your own numbers.
- Only what changed goes into a second round. There is no third round: leave the ticket PAUSED and write the open findings under "Decision needed".
- The exact command forms and what the gate measures are project-specific (GEMINI.md and the domain skill); do not repeat them here.

Then fill Result, set DONE, update INDEX.md, run the project's milestone status command if GEMINI.md or CLAUDE.md names one, commit ("T-NNN: short description"). Do not paste the status output into the ticket.
