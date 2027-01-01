# EShot privacy policy

Last updated January 1, 2027

This policy covers EShot for Windows and Linux, including versions 4.9.0, 5.0.0, 5.0.1 and 5.1.1. [Benoks](https://github.com/Benoks) publishes EShot.

**Taking a screenshot, pinning it, recording your screen or recognizing text does not send the content to the EShot publisher.** Upload and visual search share images with other services. If you want to keep an image on your device, use Copy or Save and check your clipboard and folder sync settings.

## Capture and local storage

When you start a capture, EShot may read the full screen to let you select a region or window. This can include notifications and other open applications. EShot processes the image, annotations and pinned views on your device. Screen recordings can include desktop sound and microphone input if enabled. You can turn off each audio source before recording and stop or cancel a recording.

- Saved images, GIFs and videos remain in your output folders until you remove them. Temporary files may be created for processing. Interrupted operations and failed conversions can leave files behind, including recoverable audio or video segments.
- EShot stores preferences such as shortcuts, output paths, capture coordinates, selected devices and service choices in your user profile. They can persist across restarts and upgrades. You can change them in Settings or remove EShot’s local settings while the app is closed.
- On Linux, the desktop portal may let EShot remember screen sharing permission for a monitor. EShot saves the portal’s restore token in local settings so it can request the same source again. You can manage permissions through your desktop’s privacy controls where available.
- Starting with 5.0.0, EShot keeps up to 50 successful uploads in `upload-history.json` in its application data folder. Entries can contain a preview image, dimensions, time, provider, share link and deletion link. This file can reveal content even after the remote link expires. You can remove individual entries or clear History in the upload dialog. To clear all local history without opening Upload, quit EShot and delete `upload-history.json`. Neither method deletes remote files.
- Copies of images, recognized text and links may remain in the system clipboard, clipboard history, backups or synced folders. Manage those copies through the relevant system or service.

## Sharing an image

**Upload can make your selection public.** In 4.9.0, choose a destination and click Upload. From 5.0.0, opening Upload, including with Ctrl+U, can start a transfer immediately. In 5.1.1, EShot remembers the last successful destination. Catbox is the initial default. Avoid triggering Upload or visual search on sensitive content. Check that you have permission to share anything that identifies someone else.

| Action | Who receives what |
| --- | --- |
| Upload to Catbox, Uguu, TmpFiles.org or temp.sh | The selected host receives the image and returns a shareable link. Catbox can associate the upload with your account if you supplied a user hash. |
| Upload to Allwebs or, in 4.9.0, Radikal Cloud | The chosen host receives the image and the API key used to authorize the upload. |
| Upload to Google Drive or Yandex Disk | The selected service receives the file and an OAuth token. EShot requests a public link. For Google Drive it requests read access for anyone with the link. |
| Visual search | EShot uploads the selected image to a public host and sends the link to Google Lens or Yandex Images through your browser. The search provider can retrieve the image. In 5.1.1 EShot tries Uguu, then TmpFiles.org if necessary. The earlier versions listed above try Catbox first and may use a saved Catbox user hash. |
| Translate OCR text | Tesseract recognizes text locally. If you choose Translate, EShot opens Google Translate with text in the browser URL. The text can remain in browser history. |

These requests go directly to the services you use. The EShot publisher does not receive a copy of your uploads, credentials, OCR text or search queries through these features. The destination can receive connection details such as your IP address and the client’s user agent. Browser requests may also include cookies or an existing sign-in. Each service controls its own retention and processing. Anyone with the link may be able to view the image. Expiring a link does not erase copies others have made.

To stop sharing, use the host’s deletion link if available, delete the file or revoke sharing in your cloud account, or contact the host. Save any deletion link you need before clearing local history. Closing a dialog or canceling a request may not remove data already received by a service.

## Credentials

EShot uses Windows Credential Manager or the Linux Secret Service through libsecret to save OAuth tokens, API keys and Catbox user hashes. If saving fails, a credential can remain available for the session. Older credentials in local settings may remain until migration succeeds. Remove saved entries from your system credential store and revoke tokens or keys with the provider to withdraw access. Removing a credential does not remove previous uploads.

## Updates and contact

EShot checks GitHub for releases and may download an update automatically on supported installations. An empty `.portable` file beside the executable or original AppImage disables background checks and silent updates. Manual checks still work. Installing optional components or OCR languages can contact GitHub or your Linux distribution’s package repositories. These requests can reveal connection details and which files you requested.

EShot has no built-in usage analytics or automatic crash reporting to the publisher. The publisher can see what you choose to post on GitHub. Report a Bug opens a GitHub form with technical details in the URL, including EShot and Qt versions, operating system, architecture, installation type and, where available, desktop and session type. GitHub receives the URL when the form opens. Review the details before submitting a public issue.

For questions, use the [EShot issue tracker](https://github.com/Benoks/EShot/issues). It is public. Keep screenshots, personal details, credentials and private links out of public reports.
