import TvShared.Ui
import TvShell.Assistant

// What the assistant understood, for as long as it is answering and a moment longer.
Caption {
    required property AssistantClient client

    text: client.message
}
