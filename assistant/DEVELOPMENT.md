# Voice assistant: development

A service that turns what is said into the remote's Assistant button into text with some facts
about it, and speaks an answer in GLaDOS's voice. For now the answer is the text itself. The
measurements and the alternatives are in the log, `docs/gabecube-findings.md`, "A voice for the
Assistant button" and "The voice assistant, step 1".

## The way through

    button held          shell: ring, decodes the remote's audio
      → D-Bus            local.assistant: Start, Audio (16 kHz PCM), Stop
      → recognize        Recognizer: Parakeet Ultra, text with punctuation, question or statement
      → D-Bus            Heard: the shell shows the text
      → answer           Answerer: at first the words themselves; later an LLM
      → speak            Voice: GLaDOS's voice; Player: on the default output

The shell keeps the button, the ring and what is on screen (`../shell/DEVELOPMENT.md`,
Assistant). The service is separate so that a crash in a model, or its memory, isn't the
shell's.

What goes to the answering step is one record per press, `Utterance`. It becomes the LLM's prompt
and its metadata, so new knowledge is a new field, not a new path. Now it has the text, the kind
(question, statement or unknown, from the punctuation the recognizer chose) and the time. Later:
who said it, and what is playing.

| File in `src/` | What |
|---|---|
| `AssistantService` | `local.assistant` on the session bus; the state of a press |
| `Engine` | The models, on a thread of their own |
| `Recognizer`, `Voice` | Audio to text, text to audio; blocking, used by `Engine` |
| `Answerer.h` | `Utterance` → what to say; `EchoAnswerer` repeats it |
| `Player` | Plays her voice |
| `SoundDip` | The output's volume while someone speaks |
| `Recordings` | Saves presses while that is switched on |
| `Client`, `Wav` | The commands (`assistant help`) and their files |

## Choices

- **sherpa-onnx**, a C++ library, runs the recognizer and the voice, and can run voice
  fingerprints and voice isolation, all on the CPU, so games keep the GPU. Its prebuilt libraries
  run on SteamOS. Only its C interface is used: the C++ one is built with GCC's old
  `std::string`, which can't be mixed with Qt.
- **Loaded on the press**, unloaded after five idle minutes: the recognizer takes 1.3 s to load
  on gabecube, which the speaking hides, and over 1 GB of memory, which a game may need. If
  memory runs out, the service goes before a game does (`OOMScoreAdjust`).
- **The sound dips while the button is held**, on the output, so it works for every program. The
  volume to go back to is in a file while it is down, because PipeWire remembers an output's
  volume across restarts: `assistant.service` runs `assistant restore-sound` however the service
  ends. The dip is over before she speaks, as it would turn her down too.
- **A press always ends**: three seconds without audio count as a release, for when the shell or
  the remote goes away while the button is held.
- **PipeWire's own programs** (`pw-cat`, `wpctl`) play, record and set the volume. Each does one
  thing for a moment, and stopping her is ending a process.
- **espeak-ng gives the pronunciation**: the voice was trained on its phonemes, and SteamOS
  ships the program. sherpa-onnx's word list is the fallback should SteamOS drop it; it leaves
  out numbers and the names it doesn't know.
- **English.** The recognizer knows Czech and Swedish too; GLaDOS's voice is English only.
- **Models are downloaded, never committed**: `fetch-models.sh` gets them by checksum. GLaDOS's
  voice is made from the game's audio, and this repository is public.
- **What is said isn't logged**, only its length and how long it took. The words are in the
  recordings, when those are on.

## Recordings

`assistant record on` keeps recording the output's monitor, so that a saved press has the
machine's sound from a second before it: the room hears the machine later than the monitor does,
by the TV's and the soundbar's delay. The monitor is before the output's volume, so the dip isn't
in it. `microphoneDelayMs` in the `.json` is the time from the press to the remote's first packet;
the delay of the room and of Bluetooth is not measured.

## Building and trying

`./fetch-models.sh` once, then `./build.sh` (in the SteamOS toolchain image) and `./deploy.sh`.
`assistant press <file>` goes the same way as the remote, so the whole path can be tried without
speaking; `assistant transcribe <files>` only recognizes, to compare versions on saved clips.
Logging categories: `assistant.service`, `assistant.recognizer`, `assistant.voice`,
`assistant.player`, `assistant.dip`, `assistant.recordings`, `assistant.engine`.

## Next

1. **A test set** from recordings: a quiet room, music with singing, a film with dialogue, and
   the same sentence as a statement and as a question. Later steps are measured on it.
2. **Questions.** If the recognizer writes "?" only from the wording, the pitch at the end of the
   sentence decides.
3. **Over the TV's sound.** Compare the dip, taking the known sound out (LocalVQE), and both.
   Keep the simplest that works.
4. **Who is speaking**: a short sample from each person, recorded once. It also lets VoxLock keep
   that person's voice and drop the others.
5. **An LLM answers** in place of `EchoAnswerer`, on mikoshi.

Smaller ones:

- The words only show on the shell's own screen, not over a game or an app (the shell's
  planned overlay layer).
- What plays goes on at full volume while she speaks. Turning down everything but her needs
  the volume of each program's stream instead of the output's.
