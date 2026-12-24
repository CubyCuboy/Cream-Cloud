# Wii U Drive trash: permission preflight and verified receipt

The action sends an item to Google Drive's trash, not permanent deletion. With the currently linked account and existing `drive.file` authorization, the confirmed selection is first re-read through `files.get` with `supportsAllDrives=true`, selecting only its identifier, parent, MIME type, trash state, app authorization, ownership flag, shared-drive flag, and `capabilities.canTrash`. A changed parent/type, explicit lack of app authorization, non-owner in My Drive, false or absent capability, or failed read stops before the write. Shared-drive access still depends on Drive's own per-item capability; the support flag acknowledges the API contract for an already selected item, not access to any other drive.

If the read finds the selected item already in trash, report that existing state without writing again. Otherwise send one metadata PATCH with `trashed:true`, requesting `id,trashed`. Success requires the matching ID and explicit true value in the returned JSON (or in one subsequent read-only receipt verification after an ambiguous 2xx). No DELETE, child iteration, sharing change, automatic mutation retry, scope expansion, or recovery attempt is made.

If Google rejects the request, the existing terminal error view reports the HTTP status and any recognized structured error reason. Only an allowlisted reason code is exposed; the raw response and server message (which can contain identifiers or account data) aren't displayed. App authorization, file ownership, per-item permission, policy, rate limits and unconfirmed replies have distinct explanations. The actual reason for the reported 403 cannot be determined without the real receipt; the request contract and missing preflight/capability and receipt checks were verified in source.

Official references:

- [Trash files and folders](https://developers.google.com/workspace/drive/api/guides/delete)
- [File capabilities and ownership/authorization fields](https://developers.google.com/workspace/drive/api/reference/rest/v3/files)
- [Metadata PATCH and permitted scopes](https://developers.google.com/workspace/drive/api/reference/rest/v3/files/update)
- [Shared-drive support](https://developers.google.com/workspace/drive/api/guides/enable-shareddrives)
- [Drive error reason codes](https://developers.google.com/workspace/drive/api/guides/handle-errors)

The synthetic host check uses a fake metadata endpoint and PATCH recorder to prove no mutation on refusal, stale parent, invalid ID, absent capability, cancellation, or already-trashed item. It also checks the precise success receipt and finite error/success visuals. No live Drive account, user file, SD card, or hardware is required.

## Follow-up after a physical HTTP 403

A Wii U screenshot of the failure for the `Respaldo múltiple` folder showed only HTTP 403, no structured reason; the backup was uploaded from Wii U. This is a **folder grouping multiple saves**, not necessarily a newly created object: `ensure_folder` can reuse a previously accessible group under Saves. Uploading into a folder doesn't prove its ownership or trash capability. The upload's finalization already uses a metadata PATCH, so there is no evidence that every PATCH is blocked. A real provider refusal cannot be diagnosed from the status number alone.

This follow-up:

- fixes refresh form escaping for every parameter and prevents silently proceeding with an empty access token; a refreshed OAuth reply that explicitly lacks a Drive write grant stops the trash job before any file request;
- uses explicit GET and a single JSON metadata PATCH, correct percent-encoded query fields, body length, JSON acceptance and libcurl content decoding, retaining HTTP error bodies;
- captures an immutable diagnostic for the **session renewal, permission lookup, move, or read-only receipt verification** phase before another request can replace its response. The diagnostic distinguishes an empty, non-JSON, truncated, or JSON response without a recognized reason, and recognizes the known Drive, OAuth and Bearer authentication error codes. It never stores a server's raw messages, URLs, returned account details, file IDs, authorization headers or token contents in the diagnostic;
- does not claim that an unclassified 403 was a file permission problem. A 403 is never retried or overridden. For an ambiguous 2xx response only, one exact-ID read-only GET may confirm whether trash was applied; no second mutation occurs. If verification itself fails, the result remains explicitly unconfirmed.

Use the phase, HTTP/curl code, and reason or response category shown by the next receipt to determine the actual cause if Google still refuses. Do not broaden OAuth scope, change ownership/sharing, call permanent deletion, retry an ambiguous mutation, or test against a user's live backup. The mock transport exercises the production request option code, real form construction, headers and fragmented body callbacks without contacting Google. References: [OAuth for limited-input devices](https://developers.google.com/identity/protocols/oauth2/limited-input-device), [Drive scopes](https://developers.google.com/workspace/drive/api/guides/api-specific-auth), [files.update](https://developers.google.com/workspace/drive/api/reference/rest/v3/files/update), [error diagnostics](https://developers.google.com/workspace/drive/api/guides/handle-errors), and [trash files and folders](https://developers.google.com/workspace/drive/api/guides/delete).
