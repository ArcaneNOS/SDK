#!/usr/bin/env python3

from __future__ import annotations

import argparse
import json
import sys
from typing import Any

import anyio
from mcp import ClientSession
from mcp.client.sse import sse_client


def _format_json(data: Any) -> str:
    return json.dumps(data, indent=2, ensure_ascii=True)


def _parse_tool_args(raw: str) -> dict[str, Any]:
    try:
        parsed = json.loads(raw)
    except json.JSONDecodeError as exc:
        raise ValueError(f"Invalid JSON for --args: {exc}") from exc

    if not isinstance(parsed, dict):
        raise ValueError("--args must decode to a JSON object")

    return parsed


def _print_tools(tools: list[Any]) -> None:
    if not tools:
        print("No tools exposed by server.")
        return

    print("Available tools:")
    for tool in tools:
        line = f"- {tool.name}"
        if tool.description:
            line += f": {tool.description}"
        print(line)


def _print_call_result(result: Any) -> None:
    if getattr(result, "isError", False):
        print("Tool call returned an MCP error.")

    if getattr(result, "structuredContent", None) is not None:
        print("structuredContent:")
        print(_format_json(result.structuredContent))

    content = getattr(result, "content", None) or []
    if not content:
        return

    print("content:")
    for block in content:
        block_type = getattr(block, "type", "unknown")
        if block_type == "text":
            print(block.text)
            continue
        if block_type in ("image", "audio"):
            mime = getattr(block, "mimeType", "unknown")
            payload = getattr(block, "data", "")
            print(f"[{block_type}] mime={mime} base64_bytes={len(payload)}")
            continue

        # Fallback for unhandled content block types.
        if hasattr(block, "model_dump"):
            print(_format_json(block.model_dump(by_alias=True, exclude_none=True)))
        else:
            print(str(block))


async def _run(args: argparse.Namespace) -> int:
    async with sse_client(args.url) as (read_stream, write_stream):
        async with ClientSession(read_stream, write_stream) as session:
            init = await session.initialize()
            server_name = getattr(init.serverInfo, "name", "unknown")
            server_version = getattr(init.serverInfo, "version", "unknown")
            print(f"Connected to {server_name} ({server_version})")

            if args.list_tools or not args.tool:
                tools_result = await session.list_tools()
                _print_tools(tools_result.tools)
                if not args.tool:
                    return 0

            tool_args = _parse_tool_args(args.args)
            result = await session.call_tool(args.tool, tool_args)
            _print_call_result(result)
            return 0

def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Call a Ghidra MCP server via SSE.",
    )
    parser.add_argument(
        "--url",
        default="http://localhost:8081/sse",
        help="SSE endpoint for the MCP server (default: %(default)s)",
    )
    parser.add_argument(
        "--list-tools",
        action="store_true",
        help="List available tools before optional tool call.",
    )
    parser.add_argument(
        "--tool",
        help="Tool name to call.",
    )
    parser.add_argument(
        "--args",
        default="{}",
        help='Tool arguments as JSON object, ex: \'{"address":"0x401000"}\'',
    )
    return parser

def main() -> int:
    parser = _build_parser()
    args = parser.parse_args()
    try:
        return anyio.run(_run, args)
    except KeyboardInterrupt:
        print("Interrupted.", file=sys.stderr)
        return 130
    except Exception as exc:  # pragma: no cover
        print(f"Error: {exc}", file=sys.stderr)
        return 1

if __name__ == "__main__":
    raise SystemExit(main())
