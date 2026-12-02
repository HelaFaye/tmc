#include <mgba/core/config.h>
#include <mgba/core/core.h>
#include <mgba/core/interface.h>
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/gba/input.h>
#include <mgba/internal/gba/romstats.h>
#include <mgba-util/vfs.h>
#include <mgba-util/memory.h>

#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PROGRESS_VERSION "2"
#define MAX_PATH 1024
#define MAX_VALUE 256
#define DEFAULT_RTC_EPOCH INT64_C(946684800)

static volatile sig_atomic_t sStopRequested;

struct Options {
	const char* rom_path;
	const char* input_path;
	const char* checkpoint_dir;
	const char* rom_sha1;
	const char* movie_sha256;
	const char* input_sha256;
	const char* manifest_sha256;
	const char* mgba_commit;
	uint64_t input_frames;
	uint64_t chunk_frames;
	uint64_t checkpoint_interval;
	int64_t rtc_epoch;
	bool resume;
};

struct Progress {
	uint64_t next_frame;
	uint64_t total_frames;
	uint32_t core_frame_counter;
	bool complete;
	char state_file[MAX_PATH];
	char stats_file[MAX_PATH];
	uint64_t state_fnv64;
	uint64_t stats_fnv64;
};

static void stop_signal(int signal_number) {
	(void)signal_number;
	sStopRequested = 1;
}

static void usage(const char* program) {
	fprintf(stderr,
	        "Usage: %s --rom FILE --inputs FILE --input-frames N --checkpoint-dir DIR "
	        "--rom-sha1 HEX --movie-sha256 HEX --input-sha256 HEX --manifest-sha256 HEX "
	        "--mgba-commit HEX --chunk-frames N [--checkpoint-every N] [--rtc-epoch N] [--resume] | --self-test\n",
	        program);
}

static bool parse_u64(const char* text, uint64_t* output) {
	char* end = NULL;
	errno = 0;
	unsigned long long value = strtoull(text, &end, 10);
	if (errno || !end || *end) {
		return false;
	}
	*output = (uint64_t)value;
	return true;
}

static bool parse_i64(const char* text, int64_t* output) {
	char* end = NULL;
	errno = 0;
	long long value = strtoll(text, &end, 10);
	if (errno || !end || *end) {
		return false;
	}
	*output = (int64_t)value;
	return true;
}

static bool parse_options(int argc, char** argv, struct Options* options) {
	memset(options, 0, sizeof(*options));
	options->checkpoint_interval = 10000;
	options->rtc_epoch = DEFAULT_RTC_EPOCH;
	for (int i = 1; i < argc; ++i) {
		const char* key = argv[i];
		const char* value = NULL;
		if (!strcmp(key, "--resume")) {
			options->resume = true;
			continue;
		}
		if (i + 1 >= argc) {
			return false;
		}
		value = argv[++i];
		if (!strcmp(key, "--rom")) options->rom_path = value;
		else if (!strcmp(key, "--inputs")) options->input_path = value;
		else if (!strcmp(key, "--checkpoint-dir")) options->checkpoint_dir = value;
		else if (!strcmp(key, "--rom-sha1")) options->rom_sha1 = value;
		else if (!strcmp(key, "--movie-sha256")) options->movie_sha256 = value;
		else if (!strcmp(key, "--input-sha256")) options->input_sha256 = value;
		else if (!strcmp(key, "--manifest-sha256")) options->manifest_sha256 = value;
		else if (!strcmp(key, "--mgba-commit")) options->mgba_commit = value;
		else if (!strcmp(key, "--input-frames")) {
			if (!parse_u64(value, &options->input_frames)) return false;
		} else if (!strcmp(key, "--chunk-frames")) {
			if (!parse_u64(value, &options->chunk_frames)) return false;
		} else if (!strcmp(key, "--checkpoint-every")) {
			if (!parse_u64(value, &options->checkpoint_interval)) return false;
		} else if (!strcmp(key, "--rtc-epoch")) {
			if (!parse_i64(value, &options->rtc_epoch)) return false;
		} else {
			return false;
		}
	}
	return options->rom_path && options->input_path && options->checkpoint_dir &&
	       options->rom_sha1 && options->movie_sha256 && options->input_sha256 &&
	       options->manifest_sha256 && options->mgba_commit &&
	       options->input_frames > 0 && options->chunk_frames > 0 &&
	       options->checkpoint_interval > 0;
}

static bool read_file(const char* path, uint8_t** bytes, size_t* length) {
	FILE* stream = fopen(path, "rb");
	if (!stream) {
		return false;
	}
	if (fseek(stream, 0, SEEK_END) != 0) {
		fclose(stream);
		return false;
	}
	long size = ftell(stream);
	if (size < 0 || fseek(stream, 0, SEEK_SET) != 0) {
		fclose(stream);
		return false;
	}
	uint8_t* buffer = malloc((size_t)size ? (size_t)size : 1);
	if (!buffer) {
		fclose(stream);
		return false;
	}
	if (fread(buffer, 1, (size_t)size, stream) != (size_t)size) {
		free(buffer);
		fclose(stream);
		return false;
	}
	fclose(stream);
	*bytes = buffer;
	*length = (size_t)size;
	return true;
}

static uint64_t fnv1a64(const uint8_t* bytes, size_t length) {
	uint64_t hash = UINT64_C(14695981039346656037);
	for (size_t i = 0; i < length; ++i) {
		hash ^= bytes[i];
		hash *= UINT64_C(1099511628211);
	}
	return hash;
}

static bool write_atomic(const char* path, const uint8_t* bytes, size_t length) {
	char temporary[MAX_PATH];
	if (snprintf(temporary, sizeof(temporary), "%s.tmp", path) >= (int)sizeof(temporary)) {
		return false;
	}
	FILE* stream = fopen(temporary, "wb");
	if (!stream) {
		return false;
	}
	bool ok = fwrite(bytes, 1, length, stream) == length &&
	          fflush(stream) == 0 && fsync(fileno(stream)) == 0;
	if (fclose(stream) != 0) {
		ok = false;
	}
	if (!ok || rename(temporary, path) != 0) {
		remove(temporary);
		return false;
	}
	return true;
}

static bool write_progress_atomic(const char* path, const struct Options* options,
                                  const struct Progress* progress) {
	char text[4096];
	int length = snprintf(
	    text, sizeof(text),
	    "format_version=%s\n"
	    "next_input_frame=%" PRIu64 "\n"
	    "total_input_frames=%" PRIu64 "\n"
	    "core_frame_counter=%" PRIu32 "\n"
	    "complete=%u\n"
	    "rom_sha1=%s\n"
	    "movie_sha256=%s\n"
	    "input_sha256=%s\n"
	    "manifest_sha256=%s\n"
	    "mgba_commit=%s\n"
	    "rtc_epoch=%" PRId64 "\n"
	    "stats_schema=2\n"
	    "state_file=%s\n"
	    "stats_file=%s\n"
	    "state_fnv64=%016" PRIx64 "\n"
	    "stats_fnv64=%016" PRIx64 "\n",
	    PROGRESS_VERSION, progress->next_frame, progress->total_frames,
	    progress->core_frame_counter, progress->complete ? 1u : 0u,
	    options->rom_sha1, options->movie_sha256, options->input_sha256,
	    options->manifest_sha256, options->mgba_commit, options->rtc_epoch,
	    progress->state_file, progress->stats_file,
	    progress->state_fnv64, progress->stats_fnv64);
	if (length < 0 || (size_t)length >= sizeof(text)) {
		return false;
	}
	return write_atomic(path, (const uint8_t*)text, (size_t)length);
}

static bool read_progress_text(const char* path, char* text, size_t capacity) {
	FILE* stream = fopen(path, "rb");
	if (!stream) {
		return false;
	}
	size_t got = fread(text, 1, capacity - 1, stream);
	bool ok = !ferror(stream) && feof(stream);
	fclose(stream);
	if (!ok) {
		return false;
	}
	text[got] = '\0';
	return true;
}

static bool get_value(const char* text, const char* key, char* value, size_t capacity) {
	char prefix[128];
	if (snprintf(prefix, sizeof(prefix), "%s=", key) >= (int)sizeof(prefix)) {
		return false;
	}
	const char* line = text;
	while (*line) {
		const char* end = strchr(line, '\n');
		size_t length = end ? (size_t)(end - line) : strlen(line);
		if (length >= strlen(prefix) && !strncmp(line, prefix, strlen(prefix))) {
			size_t value_length = length - strlen(prefix);
			if (value_length >= capacity) return false;
			memcpy(value, line + strlen(prefix), value_length);
			value[value_length] = '\0';
			return true;
		}
		if (!end) break;
		line = end + 1;
	}
	return false;
}

static bool get_u64_value(const char* text, const char* key, uint64_t* output) {
	char value[MAX_VALUE];
	return get_value(text, key, value, sizeof(value)) && parse_u64(value, output);
}

static bool get_hex_value(const char* text, const char* key, uint64_t* output) {
	char value[MAX_VALUE];
	char* end = NULL;
	if (!get_value(text, key, value, sizeof(value))) return false;
	errno = 0;
	unsigned long long parsed = strtoull(value, &end, 16);
	if (errno || !end || *end) return false;
	*output = (uint64_t)parsed;
	return true;
}

static bool identity_matches(const char* text, const char* key, const char* expected) {
	char actual[MAX_VALUE];
	return get_value(text, key, actual, sizeof(actual)) && !strcmp(actual, expected);
}

static bool safe_checkpoint_name(const char* name, const char* prefix) {
    size_t prefix_length = strlen(prefix);
    size_t length = strlen(name);
    if (length != prefix_length + 12 + 1 + 16 + 4 ||
        strncmp(name, prefix, prefix_length) ||
        name[prefix_length + 12] != '-' ||
        strcmp(name + length - 4, ".bin")) return false;
    for (size_t i = prefix_length; i < prefix_length + 12; ++i)
        if (name[i] < '0' || name[i] > '9') return false;
    for (size_t i = prefix_length + 13; i < length - 4; ++i) {
        char c = name[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

static bool load_checkpoint(const struct Options* options, struct mCore* core,
                            struct Progress* progress) {
	char progress_path[MAX_PATH], progress_text[4096], state_path[MAX_PATH], stats_path[MAX_PATH];
	uint64_t value = 0;
	if (snprintf(progress_path, sizeof(progress_path), "%s/progress.ini",
	             options->checkpoint_dir) >= (int)sizeof(progress_path) ||
	    !read_progress_text(progress_path, progress_text, sizeof(progress_text))) {
		fprintf(stderr, "Checkpoint manifest is missing or too large\n");
		return false;
	}
	if (!identity_matches(progress_text, "format_version", PROGRESS_VERSION) ||
	    !identity_matches(progress_text, "rom_sha1", options->rom_sha1) ||
	    !identity_matches(progress_text, "movie_sha256", options->movie_sha256) ||
	    !identity_matches(progress_text, "input_sha256", options->input_sha256) ||
	    !identity_matches(progress_text, "manifest_sha256", options->manifest_sha256) ||
	    !identity_matches(progress_text, "mgba_commit", options->mgba_commit)) {
		fprintf(stderr, "Checkpoint identity does not match ROM, TAS, input stream or mGBA pin\n");
		return false;
	}
	if (!get_u64_value(progress_text, "next_input_frame", &progress->next_frame) ||
	    !get_u64_value(progress_text, "total_input_frames", &progress->total_frames) ||
	    !get_u64_value(progress_text, "core_frame_counter", &value)) {
		fprintf(stderr, "Checkpoint frame metadata is invalid\n");
		return false;
	}
	if (value > UINT32_MAX) {
		fprintf(stderr, "Checkpoint core frame counter exceeds 32 bits\n");
		return false;
	}
	progress->core_frame_counter = (uint32_t)value;
	if (progress->total_frames != options->input_frames ||
	    progress->next_frame > progress->total_frames) {
		fprintf(stderr, "Checkpoint cursor is outside this TAS input stream\n");
		return false;
	}
	if (!get_value(progress_text, "state_file", progress->state_file, sizeof(progress->state_file)) ||
	    !get_value(progress_text, "stats_file", progress->stats_file, sizeof(progress->stats_file)) ||
	    !get_hex_value(progress_text, "state_fnv64", &progress->state_fnv64) ||
	    !get_hex_value(progress_text, "stats_fnv64", &progress->stats_fnv64)) {
		fprintf(stderr, "Checkpoint file references or checksums are invalid\n");
		return false;
	}
	if (!get_value(progress_text, "complete", state_path, sizeof(state_path)) ||
	    (strcmp(state_path, "0") && strcmp(state_path, "1"))) {
		fprintf(stderr, "Checkpoint completion flag is invalid\n");
		return false;
	}
	progress->complete = !strcmp(state_path, "1");
	if (!get_value(progress_text, "rtc_epoch", state_path, sizeof(state_path))) return false;
	int64_t checkpoint_rtc_epoch = 0;
	if (!parse_i64(state_path, &checkpoint_rtc_epoch) ||
	    checkpoint_rtc_epoch != options->rtc_epoch ||
	    !identity_matches(progress_text, "stats_schema", "2")) {
		fprintf(stderr, "Checkpoint RTC or statistics schema mismatch\n");
		return false;
	}
	if (!safe_checkpoint_name(progress->state_file, "state-") ||
	    !safe_checkpoint_name(progress->stats_file, "stats-")) {
		fprintf(stderr, "Checkpoint payload filename is unsafe\n");
		return false;
	}

	if (snprintf(state_path, sizeof(state_path), "%s/%s", options->checkpoint_dir,
	             progress->state_file) >= (int)sizeof(state_path) ||
	    snprintf(stats_path, sizeof(stats_path), "%s/%s", options->checkpoint_dir,
	             progress->stats_file) >= (int)sizeof(stats_path)) {
		fprintf(stderr, "Checkpoint path is too long\n");
		return false;
	}
	uint8_t* state = NULL;
	uint8_t* stats = NULL;
	size_t state_length = 0, stats_length = 0;
	if (!read_file(state_path, &state, &state_length) ||
	    !read_file(stats_path, &stats, &stats_length)) {
		fprintf(stderr, "Checkpoint state or statistics file is missing\n");
		free(state);
		free(stats);
		return false;
	}
	if (fnv1a64(state, state_length) != progress->state_fnv64 ||
	    fnv1a64(stats, stats_length) != progress->stats_fnv64 ||
	    state_length != core->stateSize(core) ||
	    !tmcMGbaRomStatsImport(stats, stats_length)) {
		fprintf(stderr, "Checkpoint checksum, state size or statistics schema is invalid\n");
		free(state);
		free(stats);
		return false;
	}
	bool loaded = core->loadState(core, state);
	free(state);
	free(stats);
	if (!loaded || core->frameCounter(core) != progress->core_frame_counter) {
		fprintf(stderr, "mGBA could not restore the checkpoint state/frame counter\n");
		return false;
	}
	return true;
}

static bool save_checkpoint(const struct Options* options, struct mCore* core,
                            uint64_t next_frame, bool complete) {
	struct Progress progress;
	memset(&progress, 0, sizeof(progress));
	progress.next_frame = next_frame;
	progress.total_frames = options->input_frames;
	progress.core_frame_counter = core->frameCounter(core);
	progress.complete = complete;

	size_t state_size = core->stateSize(core);
	uint8_t* state = malloc(state_size);
	if (!state || !core->saveState(core, state)) {
		free(state);
		fprintf(stderr, "Could not serialize mGBA state\n");
		return false;
	}
	size_t stats_size = tmcMGbaRomStatsExport(NULL, 0);
	uint8_t* stats = malloc(stats_size ? stats_size : 1);
	if (!stats || !stats_size || tmcMGbaRomStatsExport(stats, stats_size) != stats_size) {
		free(state);
		free(stats);
		fprintf(stderr, "Could not export aggregate ROM statistics\n");
		return false;
	}

	progress.state_fnv64 = fnv1a64(state, state_size);
	progress.stats_fnv64 = fnv1a64(stats, stats_size);
	char state_name[128], stats_name[128], state_path[MAX_PATH], stats_path[MAX_PATH];
	snprintf(state_name, sizeof(state_name), "state-%012" PRIu64 "-%016" PRIx64 ".bin",
	         next_frame, progress.state_fnv64);
	snprintf(stats_name, sizeof(stats_name), "stats-%012" PRIu64 "-%016" PRIx64 ".bin",
	         next_frame, progress.stats_fnv64);
	if (snprintf(state_path, sizeof(state_path), "%s/%s", options->checkpoint_dir,
	             state_name) >= (int)sizeof(state_path) ||
	    snprintf(stats_path, sizeof(stats_path), "%s/%s", options->checkpoint_dir,
	             stats_name) >= (int)sizeof(stats_path)) {
		free(state);
		free(stats);
		return false;
	}
	snprintf(progress.state_file, sizeof(progress.state_file), "%s", state_name);
	snprintf(progress.stats_file, sizeof(progress.stats_file), "%s", stats_name);

	bool ok = write_atomic(state_path, state, state_size) &&
	          write_atomic(stats_path, stats, stats_size);
	free(state);
	free(stats);
	if (!ok) {
		fprintf(stderr, "Could not atomically write checkpoint payloads\n");
		return false;
	}
	char progress_path[MAX_PATH];
	if (snprintf(progress_path, sizeof(progress_path), "%s/progress.ini",
	             options->checkpoint_dir) >= (int)sizeof(progress_path) ||
	    !write_progress_atomic(progress_path, options, &progress)) {
		fprintf(stderr, "Could not publish checkpoint manifest\n");
		return false;
	}

	printf("CHECKPOINT next_frame=%" PRIu64 "/%" PRIu64
	       " reads=%" PRIu64 " complete=%u\n",
	       next_frame, options->input_frames,
	       tmcMGbaRomStatsTotalReads(), complete ? 1u : 0u);
	fflush(stdout);
	return true;
}

static bool mkdir_if_needed(const char* path) {
	struct stat st;
	if (stat(path, &st) == 0) return S_ISDIR(st.st_mode);
	return mkdir(path, 0775) == 0;
}

static uint32_t read_le32(const uint8_t* p) {
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool test_load_multiple_counter(void) {
	const size_t test_rom_size = 0x1000;
	if (!tmcMGbaRomStatsEnable()) {
		fprintf(stderr, "GBALoadMultiple test: could not allocate ROM counters\n");
		return false;
	}
	struct mCore* core = mCoreCreate(mPLATFORM_GBA);
	if (!core || !core->init(core)) {
		if (core) free(core);
		fprintf(stderr, "GBALoadMultiple test: could not initialize mGBA core\n");
		return false;
	}

	mCoreInitConfig(core, "tmc-romstats-self-test");
	mCoreLoadConfig(core);
	struct GBA* gba = (struct GBA*) core->board;
	if (!gba || !gba->cpu) {
		fprintf(stderr, "GBALoadMultiple test: GBA board or ARM CPU is unavailable\n");
		mCoreConfigDeinit(&core->config);
		core->deinit(core);
		return false;
	}
	/* GBADestroy/GBAUnloadROM releases ROM mappings using GBA_SIZE_ROM0. */
	gba->memory.rom = anonymousMemoryMap(GBA_SIZE_ROM0);
	if (!gba->memory.rom) {
		fprintf(stderr, "GBALoadMultiple test: could not allocate synthetic ROM mapping\n");
		mCoreConfigDeinit(&core->config);
		core->deinit(core);
		return false;
	}
	gba->memory.romSize = test_rom_size;
	gba->memory.romMask = test_rom_size - 1;
	uint32_t* words = (uint32_t*) gba->memory.rom;
	words[0x100 / 4] = UINT32_C(0x11223344);
	words[0x104 / 4] = UINT32_C(0x55667788);
	words[0x108 / 4] = UINT32_C(0x99AABBCC);

	tmcMGbaRomStatsReset();
	const int register_mask = (1 << 0) | (1 << 2) | (1 << 5);
	GBALoadMultiple(gba->cpu, GBA_BASE_ROM0 + 0x100, register_mask, LSM_IA, NULL);

	const size_t stats_size = tmcMGbaRomStatsExport(NULL, 0);
	const size_t expected_stats_size = 40u + 4096u * 4u + 3u * 8u;
	uint8_t* stats = stats_size == expected_stats_size ? malloc(stats_size) : NULL;
	bool ok = stats && tmcMGbaRomStatsExport(stats, stats_size) == stats_size &&
	          tmcMGbaRomStatsTotalReads() == 3 &&
	          gba->cpu->gprs[0] == (int32_t) UINT32_C(0x11223344) &&
	          gba->cpu->gprs[2] == (int32_t) UINT32_C(0x55667788) &&
	          gba->cpu->gprs[5] == (int32_t) UINT32_C(0x99AABBCC) &&
	          read_le32(stats + 40) == 3 &&
	          read_le32(stats + 40 + 4096u * 4u) == 0x100u &&
	          read_le32(stats + 40 + 4096u * 4u + 4u) == 1 &&
	          read_le32(stats + 40 + 4096u * 4u + 8u) == 0x104u &&
	          read_le32(stats + 40 + 4096u * 4u + 12u) == 1 &&
	          read_le32(stats + 40 + 4096u * 4u + 16u) == 0x108u &&
	          read_le32(stats + 40 + 4096u * 4u + 20u) == 1;
	free(stats);
	mCoreConfigDeinit(&core->config);
	core->deinit(core);
	if (!ok) {
		fprintf(stderr, "GBALoadMultiple test: expected three counted ROM words at 0x100, 0x104 and 0x108\n");
	}
	return ok;
}

int main(int argc, char** argv) {
	if (argc == 2 && !strcmp(argv[1], "--self-test")) {
		if (!test_load_multiple_counter()) return 8;
		if (!tmcMGbaRomStatsEnable()) return 2;
		tmcMGbaRomStatsReset();
		tmcMGbaRomStatsRecord(0x08000000u); /* ROM0, byte 0 */
		tmcMGbaRomStatsRecord(0x0A000000u); /* ROM1 mirror of byte 0 */
		tmcMGbaRomStatsRecord(0x08001004u); /* ROM0, page 1, byte 0x1004 */
		tmcMGbaRomStatsRecord(0x0E000000u); /* SRAM region: not ROM */
		if (tmcMGbaRomStatsTotalReads() != 3) return 3;
		size_t first_size = tmcMGbaRomStatsExport(NULL, 0);
		uint8_t* first = malloc(first_size);
		if (!first || tmcMGbaRomStatsExport(first, first_size) != first_size) {
			free(first);
			return 4;
		}
		const size_t page_offset = 40;
		const size_t address_offset = page_offset + 4096u * 4u;
		bool counters_ok = memcmp(first, "TMGAST02", 8) == 0 &&
		                   read_le32(first + 8) == 2 &&
		                   read_le32(first + 36) == 2 &&
		                   read_le32(first + page_offset) == 2 &&
		                   read_le32(first + page_offset + 4) == 1 &&
		                   read_le32(first + address_offset) == 0 &&
		                   read_le32(first + address_offset + 4) == 2 &&
		                   read_le32(first + address_offset + 8) == 0x1004u &&
		                   read_le32(first + address_offset + 12) == 1;
		if (!counters_ok) {
			free(first);
			return 5;
		}
		if (!tmcMGbaRomStatsImport(first, first_size) ||
		    tmcMGbaRomStatsTotalReads() != 3) {
			free(first);
			return 6;
		}
		size_t second_size = tmcMGbaRomStatsExport(NULL, 0);
		uint8_t* second = malloc(second_size);
		bool equal = second && second_size == first_size &&
		             tmcMGbaRomStatsExport(second, second_size) == second_size &&
		             !memcmp(first, second, first_size);
		free(first);
		free(second);
		if (!equal) return 7;
		puts("ROM-STATS-SELF-TEST=PASS reads=3 pages=2 exact_addresses=2 mirror_aliases=1");
		return 0;
	}

	struct Options options;
	if (!parse_options(argc, argv, &options)) {
		usage(argv[0]);
		return 2;
	}
	if (!mkdir_if_needed(options.checkpoint_dir)) {
		fprintf(stderr, "Cannot create checkpoint directory %s: %s\n",
		        options.checkpoint_dir, strerror(errno));
		return 2;
	}

	uint8_t* rom_bytes = NULL;
	uint8_t* input_bytes = NULL;
	size_t rom_length = 0, input_length = 0;
	if (!read_file(options.rom_path, &rom_bytes, &rom_length) ||
	    !read_file(options.input_path, &input_bytes, &input_length)) {
		fprintf(stderr, "Cannot read ROM or normalized TAS input stream\n");
		free(rom_bytes);
		free(input_bytes);
		return 2;
	}
	if (input_length != options.input_frames * 2) {
		fprintf(stderr, "Input stream is %zu bytes but manifest expects %" PRIu64 " frames\n",
		        input_length, options.input_frames);
		free(rom_bytes);
		free(input_bytes);
		return 2;
	}

	struct mCore* core = mCoreCreate(mPLATFORM_GBA);
	if (!core || !core->init(core)) {
		fprintf(stderr, "Could not initialize the mGBA GBA core\n");
		free(rom_bytes);
		free(input_bytes);
		if (core) free(core);
		return 2;
	}
	mCoreInitConfig(core, "tmc-romstats");
	mCoreLoadConfig(core);
	core->opts.skipBios = true;
	core->opts.useBios = false;
	core->opts.mute = true;
	core->rtc.override = RTC_FIXED;
	core->rtc.value = options.rtc_epoch;

	struct VFile* rom_file = VFileFromConstMemory(rom_bytes, rom_length);
	if (!rom_file || !core->loadROM(core, rom_file)) {
		fprintf(stderr, "mGBA rejected the supplied GBA ROM\n");
		if (rom_file) rom_file->close(rom_file);
		mCoreConfigDeinit(&core->config);
		core->deinit(core);
		free(rom_bytes);
		free(input_bytes);
		return 2;
	}
	if (!tmcMGbaRomStatsEnable()) {
		fprintf(stderr, "Could not allocate the 64 MiB exact-address counter table\n");
		core->unloadROM(core);
		mCoreConfigDeinit(&core->config);
		core->deinit(core);
		free(rom_bytes);
		free(input_bytes);
		return 2;
	}

	core->reset(core);
	((struct GBA*)core->board)->idleOptimization = IDLE_LOOP_IGNORE;
	struct Progress progress;
	memset(&progress, 0, sizeof(progress));
	if (options.resume) {
		if (!load_checkpoint(&options, core, &progress)) {
			core->unloadROM(core);
			mCoreConfigDeinit(&core->config);
			core->deinit(core);
			free(rom_bytes);
			free(input_bytes);
			return 2;
		}
		if (progress.complete) {
			printf("TAS already complete at frame %" PRIu64 "\n", progress.next_frame);
			core->unloadROM(core);
			mCoreConfigDeinit(&core->config);
			core->deinit(core);
			free(rom_bytes);
			free(input_bytes);
			return 0;
		}
	} else {
		tmcMGbaRomStatsReset();
		progress.next_frame = 0;
	}

	/* _analyzeForIdleLoop() performs speculative GBALoad* calls over ROM
	 * code. Disable it for both fresh and restored runs so those lookahead
	 * reads do not contaminate deterministic executed-read counters. */
	((struct GBA*)core->board)->idleOptimization = IDLE_LOOP_IGNORE;

	signal(SIGINT, stop_signal);
	signal(SIGTERM, stop_signal);

	uint64_t start_frame = progress.next_frame;
	uint64_t end_frame = start_frame + options.chunk_frames;
	if (end_frame < start_frame || end_frame > options.input_frames) {
		end_frame = options.input_frames;
	}
	printf("RUN start_frame=%" PRIu64 " end_frame=%" PRIu64
	       " total_frames=%" PRIu64 " rtc_epoch=%" PRId64 "\n",
	       start_frame, end_frame, options.input_frames, options.rtc_epoch);
	fflush(stdout);

	for (uint64_t frame = start_frame; frame < end_frame; ++frame) {
		uint16_t keys = (uint16_t)input_bytes[frame * 2] |
		                ((uint16_t)input_bytes[frame * 2 + 1] << 8);
		core->setKeys(core, keys);
		core->runFrame(core);
		progress.next_frame = frame + 1;

		if (progress.next_frame % options.checkpoint_interval == 0 &&
		    !save_checkpoint(&options, core, progress.next_frame, false)) {
			sStopRequested = 1;
			break;
		}
		if (sStopRequested) {
			break;
		}
	}

	bool complete = progress.next_frame == options.input_frames;
	bool saved = save_checkpoint(&options, core, progress.next_frame, complete);
	printf("RUN_COMPLETE=%u NEXT_FRAME=%" PRIu64 "/%" PRIu64 "\n",
	       complete ? 1u : 0u, progress.next_frame, options.input_frames);
	fflush(stdout);

	core->unloadROM(core);
	mCoreConfigDeinit(&core->config);
	core->deinit(core);
	free(rom_bytes);
	free(input_bytes);
	if (!saved) return 1;
	return 0;
}
