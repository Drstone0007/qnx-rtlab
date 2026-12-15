# Submission night checklist

Deadline: **15 December 2026, 20:00 GMT+1** (2:00 pm EST). The Devpost form
closes itself; there is no "one more minute".

Times below assume a start at 13:00. Shift them, keep the order.

| when | step | who | done when |
|---|---|---|---|
| now | myQNX account, QNX Everywhere licence form | you | licence mail in your inbox |
| +10 min | deploy licence in myQNX License Manager, install QNX Software Center and SDP 8.0 (x86_64) | you | `C:\qnx800\qnxsdp-env.bat` exists |
| +60 min | `qnxsdp-env.bat`, then `make` in `qnx-rtlab` | you | three binaries in `build\gcc_ntox86_64\`, or paste me the errors |
| +70 min | `mkqnximage --type=qemu --build --run --getip` | you | an IP address printed |
| +90 min | `scp` binaries, run `scripts/run_all.sh` on the target | you | per-mode lines on screen |
| +120 min | `scp -r` results back, `python tools\rtreport.py results --out report` | you | three SVGs, `platform: qnx` in report.md |
| +130 min | commit the QNX charts and numbers, push; I fill `docs/SUBMISSION.md` blanks | both | repo shows real QNX output |
| +150 min | record the video from `docs/VIDEO_SCRIPT.md`, upload public | you | YouTube link plays under 3:00 |
| +210 min | paste the Devpost text, pick Robotics & Medical, add repo, video, codelab link | you | Devpost says submitted |
| +240 min | buffer: fix anything that broke, re-record if needed | both | done before 19:30 |

## The licence is the only step with an outside clock

Everything else is minutes of work once `make` succeeds. If the licence mail
has not arrived after about an hour:

- Check the myQNX account: the licence may already be waiting to be accepted
  and deployed in the License Manager, and the mail is just slow.
- The QNX Everywhere page links a video walkthrough called "How to get your
  license". It is five minutes and shows exactly where the buttons are.
- Ask in the hackathon Discussions on Devpost if others are stuck on licence
  approval, and say what time you requested it. The organisers point to the
  QNX Discord (linked from the hackathon page) as the fastest place for
  technical help from the QNX team. Do not wait silently on a step that
  decides the submission.

## Devpost's own warning for the final hour

From the organiser update: *"Late submissions will not be accepted. A saved
draft is not a submission. Click Submit before the deadline. You can edit your
submission until the deadline."* So: submit once anything is presentable,
then keep improving the same submission. Do not sit on a draft polishing the
video description at 19:55.

## What the judges must see in the repo

- A public repo, open-source licence visible in the About area: done, MIT.
- Evidence of QNX use: README section "Evidence of QNX use", exact files.
- A build that genuinely works on QNX: the `make` output is the proof, and the
  CI badge only covers the host build, so say so in the video.
- A demo video under three minutes showing it running on QNX: QEMU counts.
- One category: Robotics & Medical.

## Do not ship without checking

- [ ] Devpost shows the project as submitted, not as a saved draft
- [ ] `report/report.md` starts with `platform: qnx`, not `devhost`
- [ ] No placeholder brackets left in the Devpost text
- [ ] Video is public on YouTube and under 3:00 in the player
- [ ] Repo link opens for a logged-out browser (public, not private)
- [ ] The QNX version and target are named in the submission
