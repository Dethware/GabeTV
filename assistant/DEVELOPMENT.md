# Voice assistant: development

A service that turns what is said into the remote's Assistant button into text with some facts
about it, and speaks an answer in GLaDOS's voice. Not built yet: this is the plan for it. The
measurements and the alternatives are in the log, `docs/gabecube-findings.md`, "A voice for the
Assistant button".

## The way through

    button held          shell: ring, decodes the remote's audio
      → D-Bus            local.assistant: Start, Audio (16 kHz PCM), Stop
      → clean up         later: take out what the TV plays
      → recognize        Parakeet Ultra: text with punctuation
      → describe         question or statement; later: who said it
      → answer           at first the words themselves; later an LLM
      → speak            GLaDOS's voice, on the default output

The shell keeps the button, the ring and what is on screen; it shows the text the service sends
back. The service is separate so that a crash in a model, or its memory, isn't the shell's.

What goes to the answering step is one record per press, `Utterance`. It becomes the LLM's prompt
and its metadata, so new knowledge is a new field, not a new path:

| Field | From |
|---|---|
| text | the recognizer |
| kind: question, statement or unknown, and what decided it | the wording, then the pitch at the end |
| speaker, and how sure | voice fingerprint (later) |
| time, what is playing | the machine |

## Choices

- **sherpa-onnx**, a C++ library, runs the recognizer, the voice, the voice fingerprints and the
  voice isolation, all on the CPU, so games keep the GPU. Its prebuilt libraries run on SteamOS.
- **Loaded on the press**, unloaded after a few idle minutes: the recognizer takes 1.3 s to load
  on gabecube, which the speaking hides, and over 1 GB of memory, which a game may need.
- **The sound dips while the button is held**, on the output, so it works for every program. The
  machine's own volume otherwise stays at 100 %, so the unit sets it back to that whenever the
  service ends, however it ends. The shell doesn't show the volume display for a dip.
- **English.** The recognizer knows Czech and Swedish too; GLaDOS's voice is English only.
- **Models are downloaded, never committed**: `fetch-models.sh` gets them by checksum. GLaDOS's
  voice is made from the game's audio, and this repository is public.
- **Pronunciation** comes from a word list. Words it lacks (names, titles) go through the
  `espeak-ng` program SteamOS has.

## Layout

    assistant/
      CMakeLists.txt, build.sh, deploy.sh, assistant.service   as in ../tvlink
      fetch-models.sh        sherpa-onnx and the models, by checksum
      src/
        main.cpp
        AssistantService.*   local.assistant on the session bus; the state of a press
        Utterance.h          the record above
        Recognizer.*         audio → text
        Answerer.h           Utterance → what to say; EchoAnswerer repeats it
        Voice.*              text → sound, and playing it
        SoundDip.*           the output's volume while listening
        Recordings.*         saves clips while the test setting is on
      tools/
        replay.py            runs saved clips through the service and compares

In the shell, `RemoteAssistant` sends its audio to the service instead of playing it back.

## Next

1. **GLaDOS repeats what was said**: everything in the layout above. With the test setting on,
   each press is saved on the machine (`~/.local/share/assistant/recordings`), with the sound the
   TV played at the time. Never copied into the repository.
2. **A test set** from those: a quiet room, music with singing, a film with dialogue, and the same
   sentence as a statement and as a question. Later steps are measured on it.
3. **Questions.** If the recognizer writes "?" only from the wording, the pitch at the end of the
   sentence decides.
4. **Over the TV's sound.** Compare the dip, taking the known sound out (LocalVQE), and both.
   Keep the simplest that works.
5. **Who is speaking**: a short sample from each person, recorded once. It also lets VoxLock keep
   that person's voice and drop the others.
6. **An LLM answers** in place of `EchoAnswerer`, on mikoshi.
