#!/usr/bin/env bash
# Bootstrap or activate the self-contained T2D nRF Connect SDK workspace.
#
# Run:     ./scripts/t2d.sh setup
# Activate: source scripts/t2d.sh
#
# This script supports macOS, Ubuntu, and Ubuntu running under WSL.

t2d_physical_dir() (
	CDPATH=
	cd -- "$1" && pwd -P
)

t2d_script_dir=$(t2d_physical_dir "$(dirname -- "${BASH_SOURCE[0]}")")
t2d_project_dir=$(t2d_physical_dir "$t2d_script_dir/..")
t2d_dependencies_dir="$t2d_project_dir/dependencies"
t2d_venv_dir="$t2d_dependencies_dir/.venv"
t2d_venv_python="$t2d_venv_dir/bin/python"

t2d_error() {
	printf 'error: %s\n' "$*" >&2
}

t2d_require_command() {
	if ! command -v "$1" >/dev/null 2>&1; then
		t2d_error "$2 is required. Install it and ensure it is on PATH."
		return 1
	fi
}

t2d_sdk_is_complete() {
	local sdk_dir=$1
	[[ -f "$sdk_dir/sdk_version" && \
		-x "$sdk_dir/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-gcc" && \
		-d "$sdk_dir/hosttools/bin" ]]
}

t2d_activate() {
	local sdk_version
	local sdk_dir

	if [[ ! -x "$t2d_venv_dir/bin/west" ]]; then
		t2d_error "T2D dependencies are not installed. Run ./scripts/t2d.sh setup first."
		return 1
	fi

	if [[ ! -r "$t2d_dependencies_dir/zephyr/SDK_VERSION" ]]; then
		t2d_error "Zephyr is missing. Run ./scripts/t2d.sh setup first."
		return 1
	fi

	sdk_version=$(tr -d '\r\n' < "$t2d_dependencies_dir/zephyr/SDK_VERSION")
	sdk_dir="$t2d_dependencies_dir/zephyr-sdk-$sdk_version"
	if ! t2d_sdk_is_complete "$sdk_dir"; then
		t2d_error "Zephyr SDK tools are incomplete. Run ./scripts/t2d.sh setup first."
		return 1
	fi

	export PATH="$t2d_venv_dir/bin:$sdk_dir/hosttools/bin:$PATH"
	export ZEPHYR_BASE="$t2d_dependencies_dir/zephyr"
	export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
	export ZEPHYR_SDK_INSTALL_DIR="$sdk_dir"
}

t2d_setup() {
	local sdk_version_file
	local sdk_version
	local sdk_dir

	t2d_require_command python3 'Python 3 with venv support'
	t2d_require_command git Git
	t2d_require_command cmake CMake

	mkdir -p "$t2d_dependencies_dir/.west"
	printf '%s\n' \
		'[manifest]' \
		'path = ..' \
		'file = west.yml' \
		'[zephyr]' \
		'base = zephyr' > "$t2d_dependencies_dir/.west/config"
	cd "$t2d_dependencies_dir"

	if [[ ! -x "$t2d_venv_python" ]]; then
		printf 'Creating Python environment: %s\n' "$t2d_venv_dir"
		python3 -m venv "$t2d_venv_dir"
	fi

	"$t2d_venv_python" -m pip install 'west==1.5.0'
	"$t2d_venv_python" -m west update --narrow
	"$t2d_venv_python" -m pip install \
		-r "$t2d_dependencies_dir/zephyr/scripts/requirements-base.txt" \
		-r "$t2d_dependencies_dir/bootloader/mcuboot/scripts/requirements.txt"

	sdk_version_file="$t2d_dependencies_dir/zephyr/SDK_VERSION"
	if [[ ! -r "$sdk_version_file" ]]; then
		t2d_error "West did not provide $sdk_version_file"
		return 1
	fi

	sdk_version=$(tr -d '\r\n' < "$sdk_version_file")
	if [[ ! "$sdk_version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
		t2d_error "Invalid Zephyr SDK version in $sdk_version_file: $sdk_version"
		return 1
	fi

	sdk_dir="$t2d_dependencies_dir/zephyr-sdk-$sdk_version"
	if ! t2d_sdk_is_complete "$sdk_dir"; then
		ZEPHYR_SDK_INSTALL_DIR="$sdk_dir" \
			"$t2d_venv_python" -m west sdk install \
				--install-dir "$sdk_dir" \
				--gnu-toolchains arm-zephyr-eabi
	fi

	if ! t2d_sdk_is_complete "$sdk_dir"; then
		t2d_error "Zephyr SDK was not installed at $sdk_dir. Resolve any conflicting global Zephyr SDK registrations and rerun this script."
		return 1
	fi

	printf 'T2D dependencies are ready in %s\n' "$t2d_dependencies_dir"
	printf 'Next: source scripts/t2d.sh\n'
}

t2d_usage() {
	cat <<'EOF'
Usage:
  ./scripts/t2d.sh setup   Install/update project dependencies (default).
  source scripts/t2d.sh    Activate the T2D build environment in this shell.
EOF
}

t2d_main() {
	case "${1:-setup}" in
		setup)
			if [[ $# -ne 0 && $# -ne 1 ]]; then
				t2d_usage >&2
				return 2
			fi
			t2d_setup
			;;
		help|--help|-h)
			t2d_usage
			;;
		*)
			t2d_error "Unknown command: $1"
			t2d_usage >&2
			return 2
			;;
	esac
}

if [[ "${BASH_SOURCE[0]}" != "$0" ]]; then
	t2d_activate
else
	set -euo pipefail
	t2d_main "$@"
fi
