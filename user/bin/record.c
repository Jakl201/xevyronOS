/* record: Record with the microphone. record FILE.wav [seconds, 5 without a number] */
#include <xev.h>

int main(int argc, char **argv) {
    struct audioinput a;
    static i16 b[4800][2];
    int secs = argc > 2 ? atoi(argv[2]) : 5, most = 0;
    if (argc < 2 || secs < 1 || secs > 3600) die("usage: record FILE.wav [seconds]");
    if (SC(audio, AUDIO_INPUT, &a) || !a.present) die("record: there is no microphone");
    int in = open("/dev/microphone", O_RDONLY);
    if (in < 0) die("record: /dev/microphone: %s", strerror(in));
    int out = open(argv[1], O_WRONLY | O_CREAT | O_TRUNC);
    if (out < 0) die("record: %s: %s", argv[1], strerror(out));
    u32 n = (u32)secs * 48000 * 4, sum = 0;
    u32 head[11] = {0x46464952, n + 36, 0x45564157, 0x20746D66, 16, 2 << 16 | 1, 48000, 48000 * 4, 16 << 16 | 4, 0x61746164, n}; /* RIFF, WAVE, fmt, data */
    if (write(out, head, sizeof head) != sizeof head) die("record: %s cannot be written", argv[1]);
    fdprintf(2, "%s, %d seconds\n", a.device, secs);
    while (sum < n) {
        ssize_t r = read(in, b, MIN(sizeof b, (size_t)(n - sum)));
        if (r <= 0) die("record: %s", r ? strerror((int)r) : "the microphone has stopped");
        for (int i = 0; i < (int)r / 4; i++) for (int c = 0; c < 2; c++) most = MAX(most, b[i][c] < 0 ? -b[i][c] : b[i][c]);
        if (write(out, b, (size_t)r) != r) die("record: %s cannot be written", argv[1]);
        sum += (u32)r;
    }
    printf("loudest: %d %%\n", most * 100 / 32768);
    return 0;
}
