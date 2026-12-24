# Wii U Drive trash: permission preflight and verified receipt

The action sends an item to Google Drive's trash, not permanent deletion. With the currently linked account and existing `drive.file` authorization, the confirmed selection is first re-read through `files.get` with `supportsAllDrives=true`, selecting only its identifier, parent, MIME type, trash state, app authorization, ownership flag, shared-drive flag, and `capabilities.canTrash`. A changed parent/type, explicit lack of app authorization, non-owner in My Drive, false or absent capability, or failed read stops before the write. Shared-drive access still depends on Drive's own per-item capability; the support flag acknowledges the API contract for an already selected item, not access to any other drive.

If the read finds the selected item already in trash, report that existing state without writing again. Otherwise send one metadata PATCH with `trashed:true`, requesting `id,trashed`. Success requires the matching ID and explicit true value in the returned JSON. No DELETE, child iteration, sharing change, automatic retry, scope expansion, or recovery attempt is made.

If Google rejects the request, the existing terminal error view reports the HTTP status and any recognized structured error reason. Only an allowlisted reason code is exposed; the raw response and server message (which can contain identifiers or account data) aren't displayed. App authorization, file ownership, per-item permission, policy, rate limits and unconfirmed replies have distinct explanations. The actual reason for the reported 403 cannot be determined without the real receipt; the request contract and missing preflight/capability and receipt checks were verified in source.

Official references:

- [Trash files and folders](https://developers.google.com/workspace/drive/api/guides/delete)
- [File capabilities and ownership/authorization fields](https://developers.google.com/workspace/drive/api/reference/rest/v3/files)
- [Metadata PATCH and permitted scopes](https://developers.google.com/workspace/drive/api/reference/rest/v3/files/update)
- [Shared-drive support](https://developers.google.com/workspace/drive/api/guides/enable-shareddrives)
- [Drive error reason codes](https://developers.google.com/workspace/drive/api/guides/handle-errors)

The synthetic host check uses a fake metadata endpoint and PATCH recorder to prove no mutation on refusal, stale parent, invalid ID, absent capability, cancellation, or already-trashed item. It also checks the precise success receipt and finite error/success visuals. No live Drive account, user file, SD card, or hardware is required.
