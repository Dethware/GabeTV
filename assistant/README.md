# Voice assistant

Tap the remote's Assistant button, let go, and speak: what the TV plays gets quieter, your words
appear on the screen, and GLaDOS says them back. Then the sound returns. That is all she does so
far; answering comes later.

- In YouTube she doesn't answer: what you say is searched for there.
- She stops listening when you have been silent for almost a second, or when you press the button
  again. A long pause in the middle of a sentence ends it too. If you say nothing, she gives up
  after five seconds.
- Holding the button while you speak works as well, but let go only after the last word: the
  button's click is loud in the microphone.

- It understands English best, and 24 other European languages, among them Czech and Swedish.
  Her voice is English only.
- Your voice stays on the Steam Machine: it is turned into text there. Only a search in YouTube
  goes further, as text, the same as if you had typed it.
- Pressing the button while she speaks interrupts her.
- In a game or an app she still hears and speaks, but the words show only on the TV's home
  screen.
- The first press after a while takes a moment longer. When nobody has spoken for five
  minutes, the assistant gives back the gigabyte of memory it needs.

## Install

On your computer, in this folder:

    ./fetch-models.sh   # once: downloads about 600 MB
    ./build.sh
    ./deploy.sh

The home screen (`../shell`) sends it what the remote hears, so it needs to be installed too.

## Commands

On the machine (over ssh), `~/.local/share/assistant/program/assistant help` lists them. Shown
here as `assistant`:

    assistant say "Hello there"
    assistant transcribe recording.mic.wav     what it understands from a recording
    assistant press recording.mic.wav          the same as saying it into the remote

## Recordings for testing

Off unless you turn it on, and it stays as you set it:

    assistant record on | off | status

While it is on, everything said into the remote is saved on the machine, in
`~/.local/share/assistant/recordings`, together with what the TV was playing at that moment and
what was understood. Delete the files there whenever you like.

## Remove

    ssh deck@gabecube 'systemctl --user disable --now assistant; rm -r .local/share/assistant .config/assistant .config/systemd/user/assistant.service'

This deletes the recordings as well.

## What it uses

[sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx) (Apache-2.0),
[Parakeet Ultra](https://huggingface.co/moondream/parakeet-ultra) by Moondream, from NVIDIA's
Parakeet (CC-BY-4.0), [Silero VAD](https://github.com/snakers4/silero-vad) (MIT), and the GLaDOS
voice of [dnhkng/GLaDOS](https://github.com/dnhkng/GLaDOS). They are downloaded, not part of this
repository.
