/** Violation of the Oly usage contract (dead entity, missing component, block outside the callback...). */
export class ContractError extends Error {

  constructor(message: string) {
    super(message);
    this.name = "ContractError";
  }
}

/** The loaded WASM lacks a declaration the TS namespaces name, or declares it with another layout or kind; recompile the WASM. */
export class SchemaMismatchError extends Error {

  constructor(message: string) {
    super(message);
    this.name = "SchemaMismatchError";
  }
}
