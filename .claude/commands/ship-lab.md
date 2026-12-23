Ship the current lab to GitHub: $ARGUMENTS

Every git and gh action below is a gate. Show me what you'll do and wait for "go".

1. Run `git status`. Confirm nothing under keys/, no *.pem or *.key, no images, sstate or downloads, and no log over 1 MB is staged. Show the file list.
2. Update the README roadmap checkbox for this lab, with a link to docs/<lab>/README.md.
3. Propose the commits (split by purpose: feat, fix, docs, test) with messages. Wait for "go", then commit.
4. Run `gh auth status`. If I'm not logged in, ask me to run `gh auth login` myself.
5. Push the branch and open a PR with: summary, how to run, the evidence table, and what I learned. Give me the PR link and wait while I review it on GitHub.
6. After I approve, squash-merge, delete the branch, and pull main.
7. On the final day only: tag v1.0, create release notes with `gh release create`, and confirm the README renders correctly on GitHub.
