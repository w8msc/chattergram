// The version, passed in by tools/build-android.sh from CMakeLists.txt.
const appVersion = String.fromEnvironment(
  'CHATTERGRAM_VERSION',
  defaultValue: 'dev',
);
