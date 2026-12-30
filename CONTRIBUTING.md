# How to contribute

You do not need Unreal Engine, our art or anybody's permission to start. You need [git](https://git-scm.com/downloads), [Python 3](https://www.python.org/downloads/) and a C++ compiler. If this is your first pull request ever, you are in the right place: every command is written here.

- [Your first change in ten minutes](#your-first-change-in-ten-minutes) (nothing is sent, you only try)
- [From the fork to the merged change](#from-the-fork-to-the-merged-change)
- [When something goes wrong](#when-something-goes-wrong)
- [Licence of your contribution](#licence-of-your-contribution) (please read it before you write code)
- [What we look at in a review](#what-we-look-at-in-a-review)
- [What we do not take](#what-we-do-not-take)
- [What happens with your change](#what-happens-with-your-change)

**Where to ask:** [Discussions](https://github.com/hookstep/the-last-god/discussions), under Q&A. Please ask there and not in private mails, so that the next person finds the answer too. If you are stuck for longer than half an hour, ask.

## Your first change in ten minutes

You will change one number, see five foes behave worse, and let a test tell you why the number was right.

**1. Get the code and run the example.**

```sh
git clone https://github.com/hookstep/the-last-god.git
cd the-last-god
python3 try.py fight
```

(On Windows write `py try.py` wherever it says `python3 try.py`. If you have no compiler, the script prints the command that installs one.)

The last line says: `The shortest pause: 1.05 s. The hero's roll takes 0.80 s, so he can always get away.`

**2. Change the number.** Open `LastGod/Source/LastGod/Private/LGCore/LGFoeBrain.cpp` in any editor and search for `ClearGap`. You find this line:

```cpp
const float G = Pick(M, 1.25f, 1.05f, 0.90f) + (Shooters >= 2 ? 0.25f : 0.f);
```

These are the seconds between two groups of blows: on Story, on Warrior and on Godslayer. Make the middle one much shorter: `1.05f` becomes `0.40f`. Save.

**3. Look again.**

```sh
python3 try.py fight
```

Now it says: `The shortest pause: 0.40 s. The hero's roll takes 0.80 s: he CANNOT get away from every blow.` That is an unfair fight. Players feel it, but they cannot say why.

**4. Ask the test.** `FoeBrain` is short for `Tests/LGFoeBrainTests.cpp`. The first time, this builds all the rules and takes a minute or two.

```sh
python3 try.py FoeBrain
```

It is **red**, and it tells you the reason:

```
FAILED        FoeBrain
              FAIL: 1: no two blows land 0.30-0.80 s apart (30518)
              FAIL: 1: a gap is never under a roll's length
              ...
0 passed, failed: FoeBrain
```

(The number in brackets may be another one on your computer.)

**5. Put it back** and see it **green**:

```sh
git checkout LastGod/Source/LastGod/Private/LGCore/LGFoeBrain.cpp
python3 try.py FoeBrain
```

```
ok            FoeBrain: foe brain: 240606 checks, 0 failed
```

That is the whole way of working here: change a rule, run its test, look at what it says. [docs/WHERE-TO-CHANGE.md](docs/WHERE-TO-CHANGE.md) lists the file and the test for everything else you may want to change.

## From the fork to the merged change

**0. Two things to know before you write code.** You have to be 18 or older for us to take code from you. If you are younger, we are glad about issues, ideas and test reports. And you allow us to use your change in closed versions of the game too. That is not an even deal, so read it first: [Licence of your contribution](#licence-of-your-contribution).

**1. Pick something.** [docs/FIRST-ISSUES.md](docs/FIRST-ISSUES.md) has twelve tasks that are ready. Write "I take this" in its issue, so that nobody does it twice. You do not have to wait for an answer. If you find that you have no time, say so: nobody minds.

For your own idea:

- small (a mistake, a missing test, a wrong comment, a build problem): just do it, no question needed.
- larger (a new rule, a change that players would feel, more than about 200 lines, something new that must be installed): open an [idea](https://github.com/hookstep/the-last-god/issues/new?template=idea.yml) first. The game is out on both app stores, so not every good idea fits it, and we would rather say so before you spend a weekend.

**2. Make your own copy.** On [the repository's page](https://github.com/hookstep/the-last-god) press **Fork**. Then, with your GitHub name in place of `YOUR-NAME`:

```sh
git clone https://github.com/YOUR-NAME/the-last-god.git
cd the-last-god
git remote add upstream https://github.com/hookstep/the-last-god.git
```

(Do you still have the folder from the ten-minute change? Then you do not need a second one. In it, write this instead:)

```sh
git remote rename origin upstream
git remote add origin https://github.com/YOUR-NAME/the-last-god.git
```

If git has never been used on this computer, tell it who you are. GitHub shows this publicly. If you do not want to show your address, GitHub gives you a [no-reply one](https://docs.github.com/en/account-and-profile/setting-up-and-managing-your-personal-account-on-github/managing-email-preferences/setting-your-commit-email-address).

```sh
git config --global user.name "Your Name"
git config --global user.email "you@example.com"
```

**3. Make a branch.** One branch for one change.

```sh
git fetch upstream
git switch -c test-for-the-play-walls upstream/main
```

This starts from our newest state, also for your second and third change.

**4. Change the code and its test.** Rules live in `LGCore`, plain C++ without the engine. Most rules have a test in `Tests/`. A new test needs no list anywhere: a file named `Tests/LGSomethingTests.cpp` is found by itself. Every new source file begins with the same four lines about the licence. Copy them from the file next to it.

If your editor underlines the includes, add `LastGod/Source/LastGod/Public` to its include path. `try.py` does not need that.

**5. Run the tests.** First the ones you touched, then all of them.

```sh
python3 try.py PlayWalls
python3 try.py
```

If one fails that has nothing to do with your change, do not hunt it. Say it in the pull request.

Did you change something on the Unreal side? Then play it in the [sandbox](LastGod/Plugins/Sandbox/README.md), and add a picture to the pull request if there is something to see. If you do not have Unreal, that is fine: write it down.

**6. Commit.**

```sh
git add -A
git status
git commit -m "Tests for the play walls: overlapping areas leave no wall inside"
```

Look at what `git status` lists: only files that belong to your change should be there.

**7. Send it.** The first time, GitHub asks you to sign in. On Windows a browser window usually opens by itself. On a Mac or Linux the easiest way is GitHub's own tool: install it from https://cli.github.com, run `gh auth login`, choose HTTPS and the browser, and say yes when it asks about git. Your GitHub password does not work in the terminal.

```sh
git push -u origin test-for-the-play-walls
```

git prints a link. Open it and press **Create pull request**. The form asks what was wrong, what you changed, and **what you tested and what you did not**. "I could not try this in Unreal" is a good and honest answer. We can.

**8. Agree to the grant, once.** Before we merge your first pull request, post this sentence as a comment on it. [What it means](#licence-of-your-contribution) is further down.

> I have read the Contributor Grant, version 1, and I agree to it.

**9. What comes next.** GitHub runs all tests on Linux and on a Mac. For your first pull request we have to press a button before they start, so they may wait for us. Then a person reads your change.

- We try to give a first answer **within a week**. We are a small team, so it can take longer around a release. If you have heard nothing for a week, write one line in the pull request. That is not rude, it helps.
- If we ask for something, change it on the same branch, commit and `git push`. The pull request updates itself.
- One person of ours has to approve it. Then we merge it as one commit under your name.

## When something goes wrong

**I committed to `main` and not to a branch.** Nothing is lost:

```sh
git branch my-change
git fetch upstream
git reset --hard upstream/main
git switch my-change
```

(`git reset --hard` throws away what is not committed yet. Commit first.)

**GitHub says that my branch has conflicts.**

```sh
git fetch upstream
git rebase upstream/main
```

git stops at each file that both sides changed. Open it, keep what is right, then `git add` that file and `git rebase --continue`. At the end `git push --force-with-lease`. If it gets confusing, `git rebase --abort` puts everything back, and you can ask us for help in the pull request.

**`git push` says "Authentication failed" or "Permission denied".** Sign in as step 7 says. If you are signed in, look at `git remote -v`: behind `origin` your own GitHub name must stand, not `hookstep`.

**`try.py` finds no compiler, or the build stops.** Write in [Does not run](https://github.com/hookstep/the-last-god/issues/new?template=does-not-run.yml) and paste the output. That is worth a lot to us.

**A test that reads code as text fails.** Some tests open a `.cpp` file and look for the line that calls a rule. If you renamed something, such a test can fail although nothing broke. Then change the test in the same pull request and say why.

## Licence of your contribution

Before we merge your first pull request, post this sentence as a comment on it, from your own GitHub account:

> I have read the Contributor Grant, version 1, and I agree to it.

Once is enough, for later pull requests too. If the grant ever changes, it gets a new version number and we ask again. You do not need to sign off your commits.

### Contributor Grant, version 1

1. **It stays yours.** You keep the copyright in your contribution. "Contribution" means code, data or text that you send to this repository, in a pull request, an issue or a comment.
2. **Everybody gets it** under the Mozilla Public License 2.0, worldwide and for the full term of copyright.
3. **We get one more right.** You give the owner of HookStep, the studio in India that publishes THE LAST GOD, and his successors, assigns and licensees a worldwide, non-exclusive, transferable licence, for the full term of copyright, to use, change, publish, sell and sublicense your contribution under any terms, closed ones too. It includes the patent claims you control that your contribution itself would infringe. You cannot withdraw it, and it does not lapse if it is not used. No payment is due.
4. **You may give this.** You wrote the contribution, or you have the right to give it on these terms. If an employer, a school or a client could claim it, you have their permission.
5. **You are 18 or older.** If you are younger, we are glad about issues, ideas and test reports, but we cannot take code from you.

### What this means in plain words

The deal is not even, and we would rather say so here. If you ship changed versions of our files, you must publish those files. We may also use your change in a closed version, we sell the game, and later versions of our own code may be closed.

What has been published here under the Mozilla Public License stays under it. Nobody can take that back, and that includes us. We merge a change here, in public, before it goes into the game.

For a large contribution we may ask you to sign the same grant on paper.

## What we look at in a review

- **Does it do one thing?** Two changes are easier as two pull requests.
- **Is there a test?** Best is one that fails without your change and passes with it.
- **Does it keep the game as it is for players?** A change that players would feel sits behind a console variable `lg.Something`, where 0 plays as before. The code does this everywhere, so any change can be compared and switched off.
- **Can the next person read it?** Comments say *why*, in plain words. Tabs, Unreal naming (`FName`, `bFlag`), no `using namespace std`. The unit is in the name when it could be mistaken: `ReachM`, `DropCm`, `HoldS`.
- **Rules in `LGCore`, pictures in the Unreal file.** If you write a decision on the Unreal side, we will ask you to move it to where a test can reach it.

## What we do not take

- Changes that only reformat, rename or reorder code
- Story, characters, art, voices and music are not part of this project. Please do not send any
- Anything that brings back the parts we left out: selling and checking purchases (the part that does it is not here, a small stand-in is), the check that a copy is genuine, our servers
- Advertising, tracking, or anything that sends data about players somewhere
- Code copied from Unreal Engine, changed or not, and engine shaders
- Anything from Fab, Quixel Megascans, MetaHuman or Epic's samples, and numbers read out of such files
- Code under the GPL, LGPL or AGPL, and anything under a Creative Commons ShareAlike or NonCommercial licence
- Built files (`Binaries/`, `.uasset`, `.a`, `.so`, `.dll`, `.dylib`) and files taken out of the shipped game

Please do not paste code, art or files of these kinds into an issue or a comment either. Code under MIT, BSD or Apache-2.0 is fine: keep its notice and add a line to [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

About AI tools: [AI-POLICY.md](AI-POLICY.md). A weakness that others could misuse: please [in private](SECURITY.md), not in an issue.

## What happens with your change

1. **It is merged here.** From then on it is part of this repository, with your name in the history.
2. **We carry it over.** This repository is a copy of our private project without the art. We take your change over there by hand and try it in the full game on real phones.
3. **It may ship.** If it does well there, it goes out with one of the next versions on Google Play and the App Store.

We cannot promise step 3, or a date. Changes to tests, tools and documents help everybody here and never show in the game. A change to a rule can turn out wrong on a phone in a way that nobody could see here. If we leave a change out of the game, we try to say so in the pull request, and why.

There is no pay for contributions. If you want your work here for your studies or an application, link to the merged pull request: it shows the change, the review and your name.
