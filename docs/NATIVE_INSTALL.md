# Install PStube Native Beta 1.0

## Requirements

- A compatible jailbroken PS5 with a native-app loader/registration method, such as ShadowMount.
- Internet access and a PS5 controller. Google sign-in is optional.
- A way to copy files into the console's `/data` directory, normally FTP or USB using your existing setup.

OnionHEN and websrv are no longer required to launch PStube Native. You must still
activate the jailbreak/native loader required by your own setup after a restart.
Development testing used PS5 Pro firmware 13.00; this is not a guarantee for every
firmware or loader version. No system modules, Sony SDK files or jailbreak payloads
are bundled.

The executable-only update has been tested on the development console. The full
package uses the same executable/runtime with clean public title metadata; first
installation on other consoles/loaders still needs testing.

## First native installation

1. Download `PStube-Native-Beta-1.0-Full.zip` and verify it against `SHA256SUMS`.
2. Extract it. Copy the **complete** `homebrew/PPSA99921` folder to `/data/homebrew/PPSA99921`.
   Keep `eboot.bin`, `sce_module/libc.prx`, `sce_sys/param.json`, `sce_sys/icon0.png`
   and `fixtures/pstube-ca.pem` together in that layout.
3. Register/refresh that application using your compatible native loader's documented
   application installation function. Loader controls vary; copying files alone does
   not necessarily create a home-screen entry. Ensure PPSA99921 is not used by another app.
4. Launch **PStube Native Beta 1.0** from the PS5 home screen. An existing test entry
   may retain the name **PStube Native Decoder Test**.

Do not install from a different app's title metadata or copy anything into console
system folders. This release registers as a homebrew native title, not an official
signed Sony package. Do not execute `eboot.bin` as a Payload Manager/websrv ELF.

## Update an already registered native test installation

1. Close PStube completely.
2. Download `PStube-Native-Beta-1.0-Update.zip` and verify its checksum.
3. Copy only its `homebrew/PPSA99921/eboot.bin` over `/data/homebrew/PPSA99921/eboot.bin`.
4. Keep the existing runtime, CA file and registered title metadata. Relaunch the app.

The Update ZIP is executable-only; it is not sufficient for a first installation.
The older software-decoder homebrew is a separate application; do not overwrite its
`eboot.elf`. Native and older versions may not share all preferences/accounts. Keep
existing `/data` account/library files and use native sign-in if your account is not
restored. No saved sign-ins or console logs are included in this release.

## Report a problem

Include the internal build (163), console model, firmware/loader version, video ID,
source resolution and the steps that caused the issue. The app writes
`/data/pstube-native-title-v163.log`. Review logs before posting: account information,
signed media links or personal browsing details may be present. Do not post account
files or access tokens. Older releases remain available for rollback.
