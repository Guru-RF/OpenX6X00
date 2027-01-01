# Helping with OpenX6X00

Thank you for wanting to help. You don't need to write code: a clear report or a test on a real radio helps just as much.

## Without code

- **Report a problem** or **suggest a feature:** the README says [how to report](README.md#reporting-a-problem) and
  [how to ask](README.md#requesting-a-feature). [SCOPE.md](SCOPE.md) says what the project is for.
- **Report a security problem** privately, never in a public issue: see [SECURITY.md](SECURITY.md).
- **Test a release.** Many fixes are only checked on a PC. If an issue asks for a test and you have that radio, tell us
  the version and what happened, also when it works.
- **Translate.** Translations are moving to Weblate, a website where you translate in the browser. Please ask on
  [#365](https://github.com/Guru-RF/OpenX6X00/issues/365) before you change a `.po` file by hand.
- **Improve the manual,** [docs/MANUAL.md](docs/MANUAL.md). Say if something is wrong or hard to follow.

## Send a change

1. **For anything bigger than a small fix, ask on an issue first.** Someone may be working on it already.
2. **One subject per pull request.** Small ones are easier to review.
3. **Try it on a PC.** You don't need a radio: [host/README.md](host/README.md) shows how to run the radio's screens on
   Linux, or in Docker on other systems.
4. **Run the tests for the part you changed.** They are in `tools/`, mostly one folder for each part. For example:
   `make -C tools/wspr_hop test`. If you fix a bug, add a test for it where you can.
5. **Update the manual** if people will see a difference.
6. **Keep to the style of the code around it.** `.clang-format` has the settings.

In the pull request, please say:

- what it changes and why, and the issue it is for: `References #123`
- what you tested and how: on a PC, or on an X6100 or X6200, with the version
- **what you have not tested.** "Not tried on a radio" is fine, as long as we know
- whether AI helped to write it

**Take extra care with anything that transmits, updates the radio or changes how it starts.** A mistake there can put a
signal where it shouldn't be, or stop a radio from working. Say clearly what you checked. Test into a dummy load first.

## Licence

The project's licence is in [LICENSE](LICENSE). Only send work that you may share under it. Name the source and licence
of anything you bring in from another project. Programs in the firmware must be open source.
