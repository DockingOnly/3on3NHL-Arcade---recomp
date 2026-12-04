# Signing the launcher (SignPath Foundation)

Windows SmartScreen warns about `NHL 3on3 Launcher.exe` because it is downloaded and unsigned.
Only the launcher needs a signature: `nhl3on3.exe` is compiled on the player's PC, so it never
carries the "downloaded from the internet" mark that SmartScreen checks.

The SignPath Foundation signs open-source projects for free. Their rules are at
<https://signpath.org/terms>. What they mean here:

- **Built in CI.** The signed exe must come from a GitHub-hosted runner:
  [.github/workflows/launcher.yml](../.github/workflows/launcher.yml) builds it there, with the same
  publish settings as `tools/make_release.ps1`.
- **Every signature is approved by hand** on signpath.io, by an Approver (below).
- **A code signing policy on the project page:** the README's "Code signing policy" section.
- **Privacy:** anything that contacts a server the player didn't choose has to be described and
  possible to turn off. The launcher's update check is the only one; the update download
  itself runs only when the player clicks Update now (README, "Code signing policy").
- **MFA** on GitHub and SignPath for everyone on the team.

## 1. Apply

Apply at <https://signpath.org/apply> (the form has a reCAPTCHA and asks for your name and
email, so the maintainer fills it in). Draft answers, in the form's order:

| Field | Answer |
| --- | --- |
| Project Name | 3 on 3 NHL Arcade PC port |
| Repository URL | https://github.com/DockingOnly/3on3NHL-Arcade---recomp |
| Homepage URL | https://github.com/DockingOnly/3on3NHL-Arcade---recomp |
| Download URL | https://github.com/DockingOnly/3on3NHL-Arcade---recomp#code-signing-policy (the form wants a page that mentions SignPath; the README's Download section links the releases) |
| Privacy Policy URL | https://github.com/DockingOnly/3on3NHL-Arcade---recomp#code-signing-policy |
| Wikipedia URL | (leave empty) |
| Tagline | An open-source launcher that builds a native PC port of 3 on 3 NHL Arcade from the player's own copy of the game. |
| Category | Games (or the closest the list offers) |
| Description | A Windows launcher for a fan-made, MIT-licensed PC port of the Xbox 360 game 3 on 3 NHL Arcade, made with the ReXGlue static recompiler. It ships no game code or data: it unpacks the player's own Xbox Live Arcade package and compiles the PC version from it on their PC, then starts it. The only file to sign is the launcher, `NHL 3on3 Launcher.exe` (self-contained .NET 8), built by GitHub Actions. |
| Reputation | DockingOnly is a verified developer on RecompLauncher (https://recomplauncher.com), and the port's listing there has been requested. Public releases since November 2026: https://github.com/DockingOnly/3on3NHL-Arcade---recomp/releases |
| Maintainer Type | Individual |
| Build System | GitHub Actions |
| First / Last Name, Email | the maintainer's own (this becomes the SignPath account) |
| Company Name | (leave empty) |
| Primary Discovery Channel | however you found it |

## 2. Set up SignPath (after approval)

1. In SignPath, add the **GitHub.com trusted build system** to the organization, link it to the
   project, and install the SignPath GitHub App on this repository.
2. Give the project an **artifact configuration** for the zip that `actions/upload-artifact`
   makes, with the exe at its root:

   ```xml
   <artifact-configuration xmlns="http://signpath.io/artifact-configuration/v1">
     <zip-file>
       <pe-file path="NHL 3on3 Launcher.exe" product-name="3 on 3 NHL Arcade PC port">
         <authenticode-sign/>
       </pe-file>
     </zip-file>
   </artifact-configuration>
   ```

   The product name comes from `<Product>` in `launcher/Nhl3on3Launcher.csproj`; keep them the same.
3. A **release signing policy** that needs manual approval.
4. In this repository's **Settings → Secrets and variables → Actions**:
   - secret `SIGNPATH_API_TOKEN`: a SignPath API token with submitter permission;
   - variables `SIGNPATH_ORGANIZATION_ID`, `SIGNPATH_PROJECT_SLUG`, `SIGNPATH_SIGNING_POLICY_SLUG`.

   Until `SIGNPATH_ORGANIZATION_ID` is set, the workflow builds the launcher and stops there.

## 3. Release with the signed launcher

1. Bump `<Version>` and commit as usual.
2. Push the `v<version>` tag. The Launcher workflow builds the exe and sends it to SignPath.
   Approve the request on signpath.io; the run then uploads `nhl3on3-launcher-signed`.
3. Download it and build the release around it:

   ```powershell
   gh run download <run id> -n nhl3on3-launcher-signed -D out\ci-launcher
   pwsh tools/make_release.ps1 -LauncherExe "out\ci-launcher\NHL 3on3 Launcher.exe" -Zip
   ```

   `make_release.ps1` refuses an exe whose version differs from the release or whose signature
   isn't valid.

SmartScreen also weighs how many people have run a file, so the first signed releases can still
show a milder warning for a while. The "Unknown publisher" warning goes away straight away.
