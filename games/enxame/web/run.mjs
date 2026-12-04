const [modulePath, ...programArguments] = process.argv.slice(2);
const { default: createModule } = await import(modulePath);

await createModule({
  arguments: programArguments,
  onExit: (code) => {
    process.exitCode = code;
  },
});
