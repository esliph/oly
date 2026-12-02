/** What `Engine.restore` did with a save. A refused save leaves the World and the Engine unchanged. */
export interface LoadReport {
  /** Empty when the save was loaded; otherwise why it was refused. */
  readonly refusal: string;
  /** Qualified names the loading build does not know. */
  readonly droppedTypes: readonly string[];
  /** `<type>.<field>`: saved, absent now. */
  readonly droppedFields: readonly string[];
  /** `<type>.<field>`: absent from the save, zero (or the null entity) now. */
  readonly zeroedFields: readonly string[];
  /** Saved machines the loading build does not know. */
  readonly droppedMachines: readonly string[];
  /** Machines the save lacks: they start in their first state. */
  readonly startedMachines: readonly string[];
}
