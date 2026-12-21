# Voice assistant: development

A service that turns what is said into the remote's Assistant button into text with some facts
about it. If it asks for something to be opened, the shell is told what; otherwise it speaks an
answer in GLaDOS's voice, for now the text itself. The measurements and the alternatives are in the
log, `docs/gabecube-findings.md`, from "A voice for the Assistant button" on.

## The way through

    button tapped        shell: ring, decodes the remote's audio
      → D-Bus            local.assistant: Start, Audio (16 kHz PCM)
      → silence          TurnEnd: who spoke has finished; the shell closes the microphone
      → recognize        Recognizer: Parakeet Ultra, text with punctuation, question or statement
      → D-Bus            Heard: the shell shows the text
      → open?            OpenRequest: one of the shell's names; Open tells the shell, and that's all
      → answer           Answerer: at first the words themselves; later an LLM
      → speak            Voice: GLaDOS's voice; Player: on the default output

With `Dictate` instead of `Start` it ends at Heard: whoever pressed only wants the words. The
shell does so over an app that searches by voice (YouTube; `../shell/DEVELOPMENT.md`, Assistant).

The shell keeps the button, the ring and what is on screen (`../shell/DEVELOPMENT.md`,
Assistant). The service is separate so that a crash in a model, or its memory, isn't the
shell's.

**Who knows what.** The shell gives the names of what it can open (`SetNames`, with every press), the
service finds out which one is meant, and the shell opens it. So the shell knows nothing about
sentences and the service nothing about places, apps and games. An LLM can take over the middle: the
names are what it can choose from, `Open` is its tool.

What goes to the answering step is one record per press, `Utterance`. It becomes the LLM's prompt
and its metadata, so new knowledge is a new field, not a new path. Now it has the text, the kind
(question, statement or unknown, from the punctuation the recognizer chose) and the time. Later:
who said it, and what is playing.

| File in `src/` | What |
|---|---|
| `AssistantService` | `local.assistant` on the session bus; the state of a press |
| `Engine` | The models, on a thread of their own |
| `TurnEnd` | Hears when who spoke has finished |
| `Words` | The words to expect: the shell's names and the user's `words.txt` |
| `OpenRequest` | Text → which of the names is to be opened |
| `Recognizer`, `Voice` | Audio to text, text to audio; blocking, used by `Engine` |
| `Answerer.h` | `Utterance` → what to say; `EchoAnswerer` repeats it |
| `Player` | Plays her voice |
| `SoundDip` | Turns down what else plays during a press and its answer |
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
- **The sound dips from the press until she has answered**, for every program but her own voice.
  Not on the output: HDMI has no volume, and PipeWire leaves the output's volume to the hardware,
  so it changes nothing. The dip is in each program's stream, in a volume PipeWire applies but
  doesn't remember (`softVolumes`), so nothing stays turned down for good. `assistant.service`
  runs `assistant restore-sound` however the service ends, for what was playing at that moment.
- **Tap, then talk.** Letting go of the button at the end would click into the last word and, in
  the remote's hold-to-talk mode, cut it off. So the button only starts it, and the service
  decides when it is over: 0.8 s of silence after speech, 5 s without any, 30 s in all, or
  another press.
- **Silence is not the absence of sound**, as something may be playing. `TurnEnd` counts as speech
  what the Silero detector takes for it, which leaves out music and the click, and what is no more
  than 15 dB below the loudest of the voice so far, which leaves out a film's dialogue as long as
  the dip and the distance keep it quieter than that. It can miss quiet speech, which the
  recognizer still makes out, so what is recorded in 5 s without any goes to the recognizer too.
- **Expected words** are sherpa-onnx's hotwords: with each request, as they change with the games
  and with `words.txt`, which is read at every press. They need beam search, which takes 0.3 s for a
  sentence on gabecube instead of 0.17 s. Each word goes in as it is written, Capitalized and in
  small letters, which are different words to the model. One word with a letter the model doesn't
  have makes sherpa-onnx drop all of them, so those are left out.
- **What it still gets wrong is put right in the text**, from what `words.txt` says it hears
  instead. For the shell's names only in `OpenRequest`: there "letter" can mean Weather, elsewhere
  it is a letter.
- **`OpenRequest` may guess, as it has only the names to choose from**: a part of a name, or up to a
  quarter of the letters different, but only after a verb such as "open" or "play". Without one, the
  whole sentence has to be the name. Two names that fit equally well, or none after a verb that can
  only mean opening, and she says so.
- **A press always ends**: also after three seconds without audio, for when the shell or the
  remote goes away while listening. The shell closes the microphone by itself after 35 s, for when
  the service does.
- **PipeWire's own programs** (`pw-cat`, `pw-dump`, `pw-cli`) play, record and set the volumes. Each does one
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
by the TV's and the soundbar's delay. The monitor is what the room gets, dip and all. `microphoneDelayMs` in the `.json` is the time from the press to the remote's first packet;
the delay of the room and of Bluetooth is not measured.

## Building and trying

`./fetch-models.sh` once, then `./build.sh` (in the SteamOS toolchain image) and `./deploy.sh`.
`assistant press <file>` goes the same way as the remote, so the whole path can be tried without
speaking; `assistant transcribe <files>` only recognizes and says what it would open, to compare
versions and `words.txt` on saved clips.
Logging categories: `assistant.service`, `assistant.recognizer`, `assistant.voice`,
`assistant.words`, `assistant.turnend`, `assistant.player`, `assistant.dip`, `assistant.recordings`, `assistant.engine`.

## Next

1. **A test set** from recordings: a quiet room, music with singing, a film with dialogue, and
   the same sentence as a statement and as a question. Later steps are measured on it.
2. **The exact words.** The remote's sound is decoded right and speech doesn't clip (the log,
   "The remote's sound, and the word "weather""). What is left:
   - Words for a search in YouTube: artists, channels. By hand in `words.txt` for now; the user's
     own searches or the music library would know more.
   - Put how sure it is into `Utterance`: for each word and for the question mark, and what it
     hears with the likely words when that differs.
   - Compare recognizers on the test set: others did better on "weather", worse elsewhere.
3. **Over the TV's sound.** Compare the dip, taking the known sound out (LocalVQE), and both.
   Keep the simplest that works. Loud dialogue also keeps `TurnEnd` listening until 30 s.
4. **Who is speaking**: a short sample from each person, recorded once. It also lets VoxLock keep
   that person's voice and drop the others.
5. **An LLM answers** in place of `EchoAnswerer`, on mikoshi.

Another microphone, in the room instead of in the remote, would have no button click next to it,
and could listen for a name instead of a button. It would hear the TV much louder compared to the
voice, so it depends on taking the known sound out (3). The service takes 16 kHz sound from
anywhere; only the shell's part is about the remote.

Smaller ones:

- The words only show on the shell's own screen, not over a game or an app (the shell's
  planned overlay layer).
- A program that sends its sound undecoded (a film passed through to the soundbar) can't be
  turned down by PipeWire. Pausing it, over MPRIS, would be the way.
