# Reporting hardware that the plugin shows wrongly

The plugin is a beta. It was tested on two x86-64 NAS models (an AMD Ryzen
and an Intel Celeron machine) and on an Arm virtual machine, and forum
testers have tried a few Arm boards since. Hardware differs a lot: boards report their memory slots in
different ways, sensors have different names, and Arm boards describe
their devices in a device tree instead of a BIOS table. If a page shows
something wrong on your machine, a report is the fastest way to fix it.

## What to report

- A value that is wrong: a clock speed, a memory size or speed, a PCIe
  link, a disk on the wrong controller, a sensor with a wrong value.
- Something that is missing: a memory module, a network card, a sensor,
  the integrated graphics.
- A finding that is wrong for your machine, or one that is missing.
- A page that shows an error or stays empty.

## Send a report

1. In the OMV web interface, open **Diagnostics › Hardware › Report**.
2. Click the copy button at the top of the page.
3. Open the [hardware report form](https://github.com/nader-eloshaiker/openmediavault-hardwareinfo/issues/new?template=hardware.yml) (you need a free GitHub account).
4. Paste the report into the form.
5. Tell what is wrong, and what the correct value is. Say how you know it:
   the spec sheet, the BIOS setup, or the label on the part.
6. Read what you pasted, and then send the form.

The report leaves out serials and MAC addresses. It has no host name and no
IP addresses.

If you do not have a GitHub account, post the report in the forum thread
instead.

## A full recording (only when asked)

Sometimes the report is not enough, for example on an Arm board or a
machine that is very different from the tested ones. Then I can ask for a
full recording. It holds every file and command output the plugin read, so
the tests can replay your machine exactly. It also only reads.

1. In the OMV web interface, open **Diagnostics › Hardware › Report**.
2. Click **Download full recording** below the report. It takes a few
   seconds, and your browser saves `hardwareinfo-record.txt`.
3. Attach `hardwareinfo-record.txt` to the issue. If you have no GitHub
   account, attach it to a post in the forum thread.

Plugin versions before 8.0.4 have no button. There, use the command line:

1. Log in to the NAS as root (at its keyboard, or with SSH).
2. Run `hardwareinfo record --live > hardwareinfo-record.txt`.
   If you log in as another user (Armbian, for example), run
   `sudo hardwareinfo record --live > hardwareinfo-record.txt`.
   The screen shows nothing: the recording goes into the file, in the
   folder you are in (`/root` for root).
3. Print the file with `cat hardwareinfo-record.txt` and copy the text into
   the form's "Full recording" box. Line breaks from the copy do not
   matter. Or copy the file to your computer with an SFTP client such as
   WinSCP.

On an Arm board, the recording shows which names come from the kernel and
which from the plugin's own tables, so the plugin can rely on the kernel.

The recording blanks serials, UUIDs and MAC addresses before it writes the
file. The file is compressed text (gzip in base64). To read it first, run
`base64 -d hardwareinfo-record.txt | gunzip | less`.
